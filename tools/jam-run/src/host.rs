//! What CoreVM answers when the guest calls the host: console, files, video, audio and memory.

use crate::files::{Fd, Files};
use crate::guest::Guest;
use crate::output::Output;
use anyhow::{anyhow, bail, Result};
use polkakernel::{Environment, Error, FileSystem, Kernel, Machine, MachineError, Metadata, Reg, SeekFrom, SyscallOutcome};
use std::collections::{BTreeMap, VecDeque};
use std::ffi::CStr;
use std::io::{BufRead, Write};

const NONE: u64 = u64::MAX;

pub struct Host {
    pub guest: Guest,
    pub output: Output,
    pub files: Files,
    /// Messages for the program's console that it has not read
    pub typed: VecDeque<Vec<u8>>,
    pub calls: BTreeMap<String, u64>,
}

pub enum Outcome {
    Continue,
    /// The program waits for something to be typed
    WaitForInput,
    Exit(u8),
}

/// Answers the host call the guest stopped on.
pub fn answer(kernel: &mut Kernel<Host>, call_id: u64) -> Result<Outcome> {
    let host = &mut kernel.context;
    let Some(name) = host.guest.imports.get(call_id as usize).cloned() else {
        bail!("the program made an unknown host call ({call_id})");
    };
    *host.calls.entry(name.clone()).or_default() += 1;
    host.guest.package.calls += 1;
    let guest = &mut host.guest;
    let [a, b, c, d] = [0, 1, 2, 3].map(|n| guest.arg(n));
    match name.as_str() {
        "pvm_syscall" => {
            limit_buffers(guest, a, c, d)?;
            return match kernel.handle_syscall() {
                Ok(SyscallOutcome::Continue) => Ok(Outcome::Continue),
                Ok(SyscallOutcome::Exit(code)) => Ok(Outcome::Exit(code)),
                Err(_) => Err(anyhow!("system call {a} was given an invalid address")),
            }
        }
        "corevm_gas_ext" => guest.ret(u64::MAX - guest.spent_gas),
        "corevm_alloc_ext" => {
            let address = guest.alloc(a);
            guest.ret(address);
        }
        "corevm_free_ext" => guest.free(a, b),
        "corevm_yield_console_data_ext" => {
            let data = guest.bytes(b, c)?;
            host.console(a == 2, &data);
        }
        "corevm_read_console_data_ext" => {
            let Some(message) = host.typed.front() else {
                if c == 0 {
                    return Ok(Outcome::WaitForInput);
                }
                guest.ret(NONE);
                return Ok(Outcome::Continue);
            };
            guest.ret(message.len() as u64);
            if message.len() <= b as usize {
                guest.write_memory(a, message).map_err(|_| anyhow!("invalid console buffer"))?;
                host.typed.pop_front();
            }
        }
        "corevm_video_mode_ext" => host.output.video_mode(a as usize, b as usize, c.try_into().unwrap_or(0), d)?,
        "corevm_yield_video_frame_ext" => {
            host.output.video_frame(&guest.bytes(a, b)?)?;
            guest.package.output[0] += b;
            guest.package.frames += 1;
        }
        "corevm_audio_mode_ext" => host.output.audio_mode(a.try_into().unwrap_or(0), b.try_into().unwrap_or(0), c)?,
        "corevm_yield_audio_samples_ext" => {
            host.output.audio_samples(&guest.bytes(a, b)?)?;
            guest.package.output[1] += b;
        }
        "corevm_recv_message_ext" if c != 0 => guest.ret(NONE),
        "corevm_send_message_ext" => {}
        other => bail!("host call {other} is not supported by jam-run"),
    }
    Ok(Outcome::Continue)
}

/// The system call adapter makes a copy of each buffer, as large as the program says. Here impossible sizes are
/// refused, and one call reads or writes a part of the large ones, as Linux also may do.
fn limit_buffers(guest: &mut Guest, call: u64, address: u64, len: u64) -> Result<()> {
    const LIMIT: u64 = 64 << 20;
    match call {
        // getdents64, read, write, pread64 and pwrite64
        61 | 63 | 64 | 67 | 68 => {
            if address.checked_add(len).is_none_or(|end| end > 1 << 32) {
                bail!("invalid system call buffer: {len} bytes at {address:#x}");
            }
            if len > LIMIT {
                guest.set_reg(Reg::A3, LIMIT);
            }
        }
        // readv and writev: a list of addresses and lengths
        65 | 66 if len <= 1024 => {
            let mut total = 0u64;
            for n in 0..len {
                let place = address.checked_add(n * 16 + 8);
                total = total.saturating_add(place.and_then(|place| guest.read_u64(place).ok()).unwrap_or(0));
            }
            if total > LIMIT {
                bail!("the program moves {total} bytes in one system call: the limit is {LIMIT}");
            }
        }
        65 | 66 => bail!("invalid system call buffer: a list of {len}"),
        _ => {}
    }
    Ok(())
}

impl Host {
    /// Takes a line from this terminal, as a message typed in the monitor. False if there are no more.
    pub fn read_line(&mut self) -> Result<bool> {
        let mut line = Vec::new();
        if std::io::stdin().lock().read_until(b'\n', &mut line)? == 0 { return Ok(false); }
        if line.last() == Some(&b'\n') { line.pop(); }
        self.typed.push_back(line);
        Ok(true)
    }

    fn console(&mut self, stderr: bool, data: &[u8]) {
        self.guest.package.output[2] += data.len() as u64;
        let _ = if stderr { std::io::stderr().write_all(data) } else { std::io::stdout().write_all(data) };
        let _ = std::io::stdout().flush();
    }
}

impl Environment for Host {
    fn write_to_stdout(&mut self, data: &[u8]) -> Result<u64, Error> {
        self.console(false, data);
        Ok(data.len() as u64)
    }
    fn write_to_stderr(&mut self, data: &[u8]) -> Result<u64, Error> {
        self.console(true, data);
        Ok(data.len() as u64)
    }
}

impl FileSystem for Host {
    type Fd = Fd;
    fn open(&mut self, path: &CStr, _flags: u64) -> Result<Fd, Error> {
        self.files.open(path)
    }
    fn seek(&mut self, fd: &mut Fd, from: SeekFrom) -> Result<u64, Error> {
        fd.seek(from)
    }
    fn read(&mut self, fd: &mut Fd, buffer: &mut [u8]) -> Result<usize, Error> {
        fd.read(buffer)
    }
    fn read_dir(&mut self, fd: &mut Fd, buffer: &mut [u8]) -> Result<usize, Error> {
        fd.read_dir(buffer)
    }
    fn metadata(&mut self, path: &CStr) -> Result<Metadata, Error> {
        self.files.metadata(path)
    }
}

impl Machine for Host {
    fn reg(&self, name: Reg) -> u64 {
        self.guest.reg(name)
    }
    fn set_reg(&mut self, name: Reg, value: u64) {
        self.guest.set_reg(name, value)
    }
    fn read_u64(&mut self, address: u64) -> Result<u64, MachineError> {
        self.guest.read_u64(address)
    }
    fn read_u32(&mut self, address: u64) -> Result<u32, MachineError> {
        self.guest.read_u32(address)
    }
    fn read_u16(&mut self, address: u64) -> Result<u16, MachineError> {
        self.guest.read_u16(address)
    }
    fn read_u8(&mut self, address: u64) -> Result<u8, MachineError> {
        self.guest.read_u8(address)
    }
    fn read_memory_into(&mut self, address: u64, buffer: &mut [u8]) -> Result<(), MachineError> {
        self.guest.read_memory_into(address, buffer)
    }
    fn write_u64(&mut self, address: u64, value: u64) -> Result<(), MachineError> {
        self.guest.write_u64(address, value)
    }
    fn write_u32(&mut self, address: u64, value: u32) -> Result<(), MachineError> {
        self.guest.write_u32(address, value)
    }
    fn write_u16(&mut self, address: u64, value: u16) -> Result<(), MachineError> {
        self.guest.write_u16(address, value)
    }
    fn write_u8(&mut self, address: u64, value: u8) -> Result<(), MachineError> {
        self.guest.write_u8(address, value)
    }
    fn write_memory(&mut self, address: u64, slice: &[u8]) -> Result<(), MachineError> {
        self.guest.write_memory(address, slice)
    }
}
