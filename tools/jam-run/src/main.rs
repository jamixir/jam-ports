mod files;
mod guest;
mod host;
mod network;
mod output;
mod profile;
mod pvm;
mod pvm_check;
mod pvm_source;

use anyhow::{anyhow, Context, Result};
use clap::Parser;
use files::Files;
use guest::Guest;
use host::{answer, Host, Outcome};
use network::{Network, SLOT_SECONDS};
use output::Output;
use polkakernel::{Kernel, KernelState};
use profile::Profile;
use pvm::Exit;
use std::ffi::CString;
use std::io::IsTerminal;
use std::path::PathBuf;
use std::time::Instant;

/// Runs a CoreVM program on this machine, with the PVM and the gas of a Jamixir node or with another PVM.
#[derive(Parser)]
struct Options {
    /// Directory the program sees as its files
    #[arg(short, long)]
    root: Option<PathBuf>,
    /// Sets an environment variable of the program
    #[arg(short, long, value_name = "KEY=VALUE")]
    env: Vec<String>,
    /// Types a message in the program's console as it starts. When the program waits for one, it
    /// takes a line of this terminal
    #[arg(short = 't', long = "type", value_name = "TEXT")]
    typed: Vec<String>,
    /// Records DIR/video.mp4, picture and sound (needs ffmpeg)
    #[arg(short, long, value_name = "DIR")]
    out: Option<PathBuf>,
    /// Stops after this many seconds: of video or, if the program has none, of the network's time
    #[arg(short, long)]
    seconds: Option<f64>,
    /// Stops after this much gas
    #[arg(short, long)]
    gas: Option<f64>,
    /// Gas of a work package: 1e9 on a Jamixir test network, 5e9 in the Gray Paper (G_R)
    #[arg(long, default_value = "1e9", value_name = "GAS")]
    refine_gas: f64,
    /// Forgets the limits of work packages: to see if a program works, before making it fit
    #[arg(long)]
    no_limits: bool,
    /// Shows what each work package did
    #[arg(long)]
    packages: bool,
    /// Shows which functions the gas goes to and, if the program crashes, the calls that led there
    #[arg(short, long)]
    profile: bool,
    /// Runs on another PVM: the path or the https address of a library with the C interface of JIP-9.
    /// The same as the environment variable JAM_PVM
    #[arg(long, value_name = "PATH|URL")]
    pvm: Option<String>,
    /// Says if that PVM implements JIP-9, and runs nothing. It downloads an address again
    #[arg(long)]
    check_pvm: bool,
    /// The .corevm file
    #[arg(required_unless_present = "check_pvm")]
    program: Option<PathBuf>,
    /// The program's arguments
    #[arg(trailing_var_arg = true, allow_hyphen_values = true)]
    args: Vec<String>,
}

fn main() -> Result<std::process::ExitCode> {
    let mut options = Options::parse();
    if pvm_check::is_child() {
        pvm_check::child();
    }
    let chosen = options.pvm.take().or_else(|| std::env::var("JAM_PVM").ok()).filter(|pvm| !pvm.is_empty());
    let library = pvm_source::find(chosen.as_deref(), options.check_pvm)?;
    let name = chosen.clone().unwrap_or_else(|| library.display().to_string());
    if chosen.is_some() || options.check_pvm {
        pvm_check::check(&library, &name)?;
    }
    if options.check_pvm {
        println!("{name} implements JIP-9");
        return Ok(std::process::ExitCode::SUCCESS);
    }
    pvm::load(&library, &name)?;
    let program = options.program.clone().expect("clap asks for it");
    if std::io::stdin().is_terminal() {
        options.env.push("JAM_ECHO=0".into()); // this terminal shows what is typed
    }
    let file = std::fs::read(&program).with_context(|| program.display().to_string())?;
    let files = options.root.as_deref().map(Files::load).transpose()?.unwrap_or_default();
    if let Some(out) = &options.out {
        std::fs::create_dir_all(out)?;
    }
    let strings = |list: &[String]| list.iter().map(|s| CString::new(s.as_str())).collect::<Result<Vec<_>, _>>();
    let (args, env) = (strings(&options.args)?, strings(&options.env)?);
    let host = Host {
        guest: Guest::load(&file, &args, &env)?,
        output: Output::new(options.out.clone()),
        files,
        typed: options.typed.iter().map(|text| text.clone().into_bytes()).collect(),
        calls: Default::default(),
    };
    let mut kernel = Kernel::new(host, KernelState::new());
    let mut profile = options.profile.then(|| Profile::new(&kernel.context.guest.blob));
    let start = Instant::now();
    let mut network = Network { refine_gas: options.refine_gas as u64, program_size: file.len() as u64, done: Vec::new() };
    let ended = run(&mut kernel, &options, &mut network, profile.as_mut());
    report(&kernel.context, start.elapsed().as_secs_f64(), &ended);
    if let Some(chosen) = chosen {
        eprintln!("pvm      {chosen}");
    }
    if !options.no_limits && !network.done.is_empty() {
        network.report(kernel.context.output.video.as_ref().map(|v| v.refresh_rate));
    }
    if let Some(path) = kernel.context.output.finish()? {
        eprintln!("recorded {}", path.display());
    }
    if options.packages {
        network.list();
    }
    if let Some(profile) = profile {
        profile.print(&kernel.context.guest.blob, 30);
        if ended.is_err() {
            profile.print_calls(&kernel.context.guest.blob, 20);
        }
    } else if ended.is_err() {
        eprintln!("\nTo see where: link it with jam-link -g and run it with --profile (make profile and jam-cargo profile do both)\n");
    }
    ended.map(|(_, code)| std::process::ExitCode::from(code))
}

fn run(kernel: &mut Kernel<Host>, options: &Options, network: &mut Network, mut profile: Option<&mut Profile>) -> Result<(String, u8)> {
    let max_gas = options.gas.map_or(u64::MAX, |gas| gas as u64);
    let (mut package_start, mut waits) = (0u64, 0usize);
    let mut status = 0;
    let ended = loop {
        let guest = &mut kernel.context.guest;
        let package_end = if options.no_limits { u64::MAX } else { package_start.saturating_add(network.left(&guest.package)) };
        let gas_limit = package_end.min(max_gas);
        let full = !options.no_limits && guest.package.is_full();
        let result = match profile.as_deref_mut() {
            _ if full => Exit::OutOfGas,
            None => guest.run(gas_limit)?,
            Some(profile) => profile.run(guest, gas_limit)?,
        };
        match result {
            Exit::HostCall { call_id } => match answer(kernel, call_id) {
                Ok(Outcome::Exit(code)) => {
                    status = code;
                    break Ok(format!("exited with code {code}"));
                }
                Ok(Outcome::Continue) => kernel.context.guest.vm.host_return(),
                Ok(Outcome::WaitForInput) => {
                    waits += 1;
                    if !options.no_limits {
                        network.next_package(&mut kernel.context.guest, &mut package_start)?;
                    }
                    if !kernel.context.read_line()? {
                        break Ok("stopped: it waits for more input".into());
                    }
                }
                Err(error) => break Err(error),
            },
            Exit::Halt => break Ok("returned".into()),
            Exit::OutOfGas if !full && package_end >= max_gas => break Ok("stopped: gas limit".into()),
            Exit::OutOfGas => {
                network.next_package(guest, &mut package_start)?;
            }
            Exit::Panic => break Err(anyhow!("the program trapped (abort, failed assert or unreachable code)")),
            Exit::Fault { page } if guest.page_in(page) => {}
            Exit::Fault { page } => break Err(anyhow!("the program touched memory it does not own, at {page:#x}")),
        }
        // A single host call can cross the limit just as a time limit is reached.
        if !options.no_limits {
            kernel.context.guest.package.check_exports()?;
        }
        let network_time = (network.done.len().saturating_sub(waits)) as f64 * SLOT_SECONDS;
        let seconds = kernel.context.output.video.as_ref().map_or(network_time, |v| v.seconds());
        if options.seconds.is_some_and(|limit| seconds >= limit) {
            break Ok("stopped: time limit".into());
        }
    };
    let guest = &mut kernel.context.guest;
    if guest.spent_gas != package_start || guest.package.calls != 0 {
        network.end_package(guest, &mut package_start);
    }
    ended.map(|message| (message, status))
}

fn report(host: &Host, elapsed: f64, ended: &Result<(String, u8)>) {
    let gas = host.guest.spent_gas;
    eprintln!("\n--- {}", ended.as_ref().map_or_else(|e| format!("FAILED: {e}"), |(message, _)| message.clone()));
    eprintln!("gas      {} in {elapsed:.1} s on this machine", thousands(gas));
    let calls: Vec<String> = host.calls.iter().map(|(name, n)| format!("{name} {n}")).collect();
    eprintln!("calls    {}", calls.join(", "));
    if let Some(audio) = &host.output.audio {
        eprintln!("audio    {} Hz, {} channel(s), {:.1} s", audio.sample_rate, audio.channels, audio.seconds());
    }
    if let Some(video) = host.output.video.as_ref().filter(|v| v.frames > 0) {
        let raw = if video.raw { "raw" } else { "compressed" };
        let (w, h, fps) = (video.width, video.height, video.refresh_rate);
        eprintln!("video    {w}x{h} at {fps} fps, {raw}, {} frames = {:.1} s", video.frames, video.seconds());
        eprintln!("         {} gas per frame", thousands(gas / video.frames));
    }
}

fn thousands(n: u64) -> String {
    let digits = n.to_string();
    let groups: Vec<&str> = digits.as_bytes().rchunks(3).rev().map(|g| std::str::from_utf8(g).expect("digits")).collect();
    groups.join(",")
}
