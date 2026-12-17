//! Does a library do what JIP-9 says? It runs a small program and looks at every exit, in another process,
//! so that a library which crashes or never returns is also an answer.

use crate::pvm::{self, Access, Exit, Vm};
use anyhow::{bail, ensure, Result};
use std::io::Read;
use std::path::Path;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

const CHILD: &str = "JAM_PVM_CHECK_CHILD";
const NAME: &str = "JAM_PVM_CHECK_NAME";
const LIMIT: Duration = Duration::from_secs(10);

/// Adds 1 to the number at DATA, makes host call 7 and halts. At TRAP there is a trap.
/// In the order of deblob (GP A.2): no jump table, entries of 1 byte, 18 bytes of code, the code, the bitmask.
#[rustfmt::skip]
const PROGRAM: &[u8] = &[
    0, 1, 18,
    58, 8, 0, 0, 2,   //  0: load_u64 r8, 0x20000
    149, 0x88, 1,     //  5: add_imm_64 r8, r8, 1
    62, 8, 0, 0, 2,   //  8: store_u64 r8, 0x20000
    10, 7,            // 13: ecalli 7
    50, 0,            // 15: jump_ind r0
    0,                // 17: trap
    0b0010_0001, 0b1010_0001, 0b0000_0010,
];
const DATA: usize = 0x20000;
const PAGE: usize = DATA / 4096;
const HOST_CALL: u64 = 13;
const TRAP: u64 = 17;
/// The address that a program jumps to in order to halt: 2^32 - 2^16
const HALT: u64 = 0xffff_0000;
const GAS: u64 = 1_000_000;
/// What the PVM of a Jamixir node charges up to the host call
const NODE_GAS: u64 = 101;

pub fn is_child() -> bool {
    std::env::var_os(CHILD).is_some()
}

pub fn check(library: &Path, name: &str) -> Result<()> {
    let mut child = Command::new(std::env::current_exe()?)
        .arg("--check-pvm")
        .env(CHILD, library)
        .env(NAME, name)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::piped())
        .spawn()?;
    let start = Instant::now();
    let status = loop {
        if let Some(status) = child.try_wait()? {
            break status;
        }
        if start.elapsed() > LIMIT {
            child.kill()?;
            child.wait()?;
            bail!("{name} does not implement JIP-9: a program of six instructions did not end in {} s", LIMIT.as_secs());
        }
        std::thread::sleep(Duration::from_millis(1));
    };
    let mut said = String::new();
    child.stderr.take().expect("it is piped").read_to_string(&mut said)?;
    match status.code() {
        Some(0) => eprint!("{said}"),
        Some(1) => bail!("{}", said.trim_end()),
        _ => bail!("{name} does not implement JIP-9: it crashed in a program of six instructions ({status})\n{}", said.trim_end()),
    }
    Ok(())
}

pub fn child() -> ! {
    let library = std::env::var_os(CHILD).expect("is_child");
    let name = std::env::var(NAME).unwrap_or_default();
    let result = pvm::load(Path::new(&library), &name).and_then(|()| {
        behaves().map_err(|e| anyhow::anyhow!("{name} does not implement JIP-9: {e}"))
    });
    match result {
        Ok(NODE_GAS) => {}
        Ok(gas) => eprintln!(
            "warning: this PVM charges {gas} gas where a Jamixir node charges {NODE_GAS}. What jam-run says about the network's speed will not be right"
        ),
        Err(error) => {
            eprintln!("{error}");
            std::process::exit(1);
        }
    }
    std::process::exit(0)
}

/// The gas up to the host call
fn behaves() -> Result<u64> {
    ensure!(Vm::new(&PROGRAM[..10], 0).is_err(), "pvm_program_new accepts a program that is cut short");
    ensure!(Vm::new(PROGRAM, 1).is_err(), "pvm_new accepts a start that is not an instruction");
    let mut vm = Vm::new(PROGRAM, 0)?;
    ensure!(vm.gas() == 0 && vm.pc() == 0 && vm.registers() == [0; pvm::REGISTERS], "a new machine has to be all zeros");
    stops(&mut vm, Exit::OutOfGas, "with no gas")?;

    vm.set_gas(GAS);
    ensure!(vm.gas() == GAS, "pvm_gas_get does not return what pvm_gas_set set");
    stops(&mut vm, Exit::Fault { page: DATA }, "on a page without access")?;
    let mut byte = [9];
    ensure!(!vm.read(DATA as u64, &mut byte) && !vm.write(DATA as u64, &[1]), "pvm_read or pvm_write ignores the access of a page");
    vm.set_access(PAGE, 1, Access::Read);
    ensure!(vm.read(DATA as u64, &mut byte) && byte == [0], "pvm_read does not find zeros in new memory");
    ensure!(!vm.allows(DATA, 8, Access::ReadWrite) && vm.allows(DATA, 8, Access::Read), "pvm_check_access does not tell reading from writing");
    vm.set_access(PAGE, 1, Access::ReadWrite);
    ensure!(!vm.write(DATA as u64 + 4092, &[1; 8]), "pvm_write goes past the pages with access");
    ensure!(vm.write(DATA as u64, &[41]), "pvm_write fails on a page with access");

    let call = Exit::HostCall { call_id: 7 };
    stops(&mut vm, call, "at its host call")?;
    ensure!(vm.pc() == HOST_CALL, "at a host call the pc is {}, not that of ecalli, {HOST_CALL}", vm.pc());
    ensure!(vm.registers()[8] == 42, "the program computed {}, not 42", vm.registers()[8]);
    ensure!(vm.read(DATA as u64, &mut byte) && byte == [42], "the program's store is not in memory");
    ensure!(vm.gas() < GAS, "the program ran and no gas was spent");
    let gas = GAS - vm.gas();

    vm.set_register(0, HALT);
    vm.host_return();
    stops(&mut vm, Exit::Halt, "at its end")?;
    vm.zero(PAGE, 1);
    ensure!(vm.read(DATA as u64, &mut byte) && byte == [0], "pvm_zero does not clear the page");

    let mut vm = Vm::new(PROGRAM, TRAP)?;
    vm.set_gas(GAS);
    stops(&mut vm, Exit::Panic, "at a trap")?;
    Ok(gas)
}

fn stops(vm: &mut Vm, expected: Exit, place: &str) -> Result<()> {
    let exit = vm.run()?;
    ensure!(exit == expected, "{place} the program should stop with {expected:?}, not {exit:?}");
    Ok(())
}
