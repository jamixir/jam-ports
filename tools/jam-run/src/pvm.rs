//! A PVM behind the C interface of JIP-9: any library that exports it will do.

use anyhow::{anyhow, bail, Result};
use libloading::Library;
use std::path::Path;
use std::ptr::null_mut;
use std::sync::OnceLock;

pub const REGISTERS: usize = 13;

#[derive(Clone, Copy)]
#[repr(u32)]
pub enum Access {
    None = 0,
    Read = 1,
    ReadWrite = 3,
}

#[derive(Debug, PartialEq)]
pub enum Exit {
    Halt,
    Panic,
    OutOfGas,
    Fault { page: usize },
    HostCall { call_id: u64 },
}

#[repr(C)]
struct RawProgram([u8; 0]);
#[repr(C)]
struct RawVm([u8; 0]);

const OK: i32 = 0;

/// The interface as a table of functions, filled from the library. Those that jam-run does not call have to
/// be there too: without them it is not JIP-9.
macro_rules! interface {
    ($($name:ident: fn($($arg:ty),*) $(-> $ret:ty)?;)*) => {
        #[allow(dead_code)]
        struct Interface { $($name: unsafe extern "C" fn($($arg),*) $(-> $ret)?,)* }

        impl Interface {
            fn find(library: &Library) -> Result<Self, Vec<&'static str>> {
                let mut missing = Vec::new();
                // SAFETY: the types are those of pvm.h, and the library stays loaded until the end
                $(let $name = unsafe { library.get(concat!(stringify!($name), "\0").as_bytes()) }.map(|f| *f);
                if $name.is_err() { missing.push(stringify!($name)); })*
                if !missing.is_empty() { return Err(missing); }
                Ok(Self { $($name: $name.expect("it is not missing"),)* })
            }
        }
    };
}

interface! {
    pvm_program_new: fn(*const u8, u64, *mut *mut RawProgram) -> i32;
    pvm_program_new_standard: fn(*const u8, u64, *mut *mut RawProgram) -> i32;
    pvm_program_free: fn(*mut RawProgram);
    pvm_new: fn(*const RawProgram, u64, *mut *mut RawVm) -> i32;
    pvm_new_standard: fn(*const RawProgram, *const u8, u64, u64, u64, *mut *mut RawVm) -> i32;
    pvm_free: fn(*mut RawVm);
    pvm_run: fn(*mut RawVm, *mut u32, *mut u64) -> i32;
    pvm_host_return: fn(*mut RawVm, u64, *const u64) -> i32;
    pvm_gas_get: fn(*const RawVm) -> u64;
    pvm_gas_set: fn(*mut RawVm, u64) -> i32;
    pvm_pc_get: fn(*const RawVm) -> u64;
    pvm_registers_get: fn(*const RawVm, *mut u64);
    pvm_registers_set: fn(*mut RawVm, *const u64) -> i32;
    pvm_read: fn(*const RawVm, u64, *mut u8, u64) -> i32;
    pvm_write: fn(*mut RawVm, u64, *const u8, u64) -> i32;
    pvm_check_access: fn(*const RawVm, u64, u64, u32) -> i32;
    pvm_set_access: fn(*mut RawVm, u64, u64, u32) -> i32;
    pvm_zero: fn(*mut RawVm, u64, u64) -> i32;
}

static LOADED: OnceLock<Interface> = OnceLock::new();

fn pvm() -> &'static Interface {
    LOADED.get().expect("main loads the PVM first")
}

/// Loads the library that every Vm of this process runs on. The name is what the user calls it
pub fn load(path: &Path, name: &str) -> Result<()> {
    // SAFETY: loading a library runs its code. Whoever chose it trusts it: the guide says so
    let library = unsafe { Library::new(path) }.map_err(|e| anyhow!("{name} cannot be loaded on this machine: {e}"))?;
    let interface = Interface::find(&library).map_err(|missing| {
        anyhow!("{name} does not implement JIP-9: it does not export {}", missing.join(", "))
    })?;
    std::mem::forget(library);
    LOADED.set(interface).map_err(|_| anyhow!("a PVM is already loaded"))
}

/// One machine. Every method is one function of the interface.
pub struct Vm(*mut RawVm);

// SAFETY, for all the calls below: the handle comes from pvm_new and lives as long as self, the buffers
// are slices of the right length, and &mut self keeps calls on the same machine from overlapping.
impl Vm {
    /// No registers, gas or memory yet
    pub fn new(code: &[u8], pc: u64) -> Result<Self> {
        let (mut program, mut vm) = (null_mut(), null_mut());
        unsafe {
            if (pvm().pvm_program_new)(code.as_ptr(), code.len() as u64, &mut program) != OK {
                bail!("invalid program code");
            }
            let status = (pvm().pvm_new)(program, pc, &mut vm);
            (pvm().pvm_program_free)(program);
            if status != OK {
                bail!("the program cannot start at {pc}");
            }
        }
        Ok(Self(vm))
    }

    pub fn run(&mut self) -> Result<Exit> {
        let (mut reason, mut arg) = (0, 0);
        let status = unsafe { (pvm().pvm_run)(self.0, &mut reason, &mut arg) };
        Ok(match (status, reason) {
            (OK, 0) => Exit::Halt,
            (OK, 1) => Exit::Panic,
            (OK, 2) => Exit::OutOfGas,
            (OK, 3) => Exit::Fault { page: arg as usize },
            (OK, 4) => Exit::HostCall { call_id: arg },
            _ => bail!("the PVM failed: status {status}, exit {reason}"),
        })
    }

    /// Moves past the host call the program stopped on
    pub fn host_return(&mut self) {
        let (gas, registers) = (self.gas(), self.registers());
        let status = unsafe { (pvm().pvm_host_return)(self.0, gas, registers.as_ptr()) };
        assert_eq!(status, OK, "there was no host call to return from");
    }

    pub fn gas(&self) -> u64 {
        unsafe { (pvm().pvm_gas_get)(self.0) }
    }

    pub fn set_gas(&mut self, gas: u64) {
        unsafe { (pvm().pvm_gas_set)(self.0, gas) };
    }

    pub fn pc(&self) -> u64 {
        unsafe { (pvm().pvm_pc_get)(self.0) }
    }

    pub fn registers(&self) -> [u64; REGISTERS] {
        let mut registers = [0; REGISTERS];
        unsafe { (pvm().pvm_registers_get)(self.0, registers.as_mut_ptr()) };
        registers
    }

    pub fn set_register(&mut self, n: usize, value: u64) {
        let mut registers = self.registers();
        registers[n] = value;
        unsafe { (pvm().pvm_registers_set)(self.0, registers.as_ptr()) };
    }

    pub fn read(&self, address: u64, buffer: &mut [u8]) -> bool {
        unsafe { (pvm().pvm_read)(self.0, address, buffer.as_mut_ptr(), buffer.len() as u64) == OK }
    }

    pub fn write(&mut self, address: u64, buffer: &[u8]) -> bool {
        unsafe { (pvm().pvm_write)(self.0, address, buffer.as_ptr(), buffer.len() as u64) == OK }
    }

    pub fn allows(&self, address: usize, len: usize, access: Access) -> bool {
        unsafe { (pvm().pvm_check_access)(self.0, address as u64, len as u64, access as u32) == OK }
    }

    pub fn set_access(&mut self, page: usize, count: usize, access: Access) {
        let status = unsafe { (pvm().pvm_set_access)(self.0, page as u64, count as u64, access as u32) };
        assert_eq!(status, OK, "pages {page} to {page} + {count} cannot change access");
    }

    pub fn zero(&mut self, page: usize, count: usize) {
        unsafe { (pvm().pvm_zero)(self.0, page as u64, count as u64) };
    }
}

impl Drop for Vm {
    fn drop(&mut self) {
        unsafe { (pvm().pvm_free)(self.0) }
    }
}
