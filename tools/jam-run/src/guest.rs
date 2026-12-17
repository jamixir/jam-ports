//! A guest program in memory: the blob's sections, the stack, the heap and the registers.
//!
//! A page is given to the program the first time a work package touches it, as CoreVM does.

use crate::network::Package;
use crate::pvm::{Access, Exit, Vm};
use anyhow::{anyhow, bail, Result};
use polkakernel::{Machine, MachineError, Reg};
use polkavm_common::abi::{MemoryMapBuilder, VM_ADDR_RETURN_TO_HOST};
use polkavm_common::program::{ProgramBlob, ProgramParts};
use std::collections::HashSet;
use std::ffi::CString;
use std::ops::Range;

const PAGE: usize = 4096;
/// The largest thing a program can send in one call: a picture of 4096x4096, with its colors
const MAX_OUTPUT: u64 = 4096 * 4096 + 768;
const ENTRY_POINT: &str = "_pvm_start";

pub struct Guest {
    pub vm: Vm,
    pub spent_gas: u64,
    pub blob: ProgramBlob,
    pub imports: Vec<String>,
    /// What the current work package has done so far
    pub package: Package,
    in_use: HashSet<usize>,
    known: HashSet<usize>,
    owned: Vec<Range<usize>>,
    read_only: Range<usize>,
    heap_start: usize,
    heap_end: usize,
    heap_limit: usize,
    free: Vec<Range<usize>>,
}

impl Guest {
    pub fn load(file: &[u8], args: &[CString], env: &[CString]) -> Result<Self> {
        let parts = ProgramParts::from_bytes(strip_metadata(file)?.into()).map_err(|e| anyhow!("{e}"))?;
        let code = parts.code_and_jump_table.clone();
        let blob = ProgramBlob::from_parts(parts).map_err(|e| anyhow!("{e}"))?;
        let map = MemoryMapBuilder::new(PAGE as u32)
            .ro_data_size(blob.ro_data_size())
            .rw_data_size(blob.rw_data_size())
            .stack_size(blob.stack_size())
            .build()
            .map_err(|e| anyhow!(e))?;

        let (ro, rw) = (map.ro_data_address() as usize, map.rw_data_address() as usize);
        let read_only = pages(ro, map.ro_data_size() as usize);
        let owned = vec![
            read_only.clone(),
            pages(rw, map.rw_data_size() as usize),
            pages(map.stack_address_low() as usize, map.stack_size() as usize),
        ];

        let entry = blob
            .exports()
            .find(|e| e == ENTRY_POINT)
            .ok_or_else(|| anyhow!("the program has no {ENTRY_POINT}: was it linked with jam-cc?"))?
            .program_counter()
            .0;
        let imports = blob
            .imports()
            .iter()
            .map(|i| i.map_or_else(|| "?".into(), |i| String::from_utf8_lossy(i.as_bytes()).escape_debug().to_string()))
            .collect();
        let mut vm = Vm::new(&code, entry.into())?;
        for (address, data) in [(ro, blob.ro_data()), (rw, blob.rw_data())] {
            let range = pages(address, data.len());
            let (page, count) = (range.start / PAGE, range.len() / PAGE);
            vm.set_access(page, count, Access::ReadWrite);
            if !vm.write(address as u64, data) {
                bail!("the data of the program does not fit in memory");
            }
            vm.set_access(page, count, Access::None);
        }
        let heap_start = (map.heap_base() as usize).next_multiple_of(PAGE);
        let mut guest = Self {
            vm,
            spent_gas: 0,
            imports,
            package: Package::default(),
            in_use: HashSet::new(),
            known: HashSet::new(),
            owned,
            read_only,
            heap_start,
            heap_end: heap_start,
            heap_limit: (map.heap_base() as usize + map.max_heap_size() as usize) / PAGE * PAGE,
            free: Vec::new(),
            blob,
        };
        guest
            .init(
                map.stack_address_high().into(),
                VM_ADDR_RETURN_TO_HOST.into(),
                args.iter().map(|a| a.as_c_str()),
                env.iter().map(|e| e.as_c_str()),
            )
            .map_err(|_| anyhow!("the arguments do not fit in the stack"))?;
        Ok(guest)
    }

    /// Runs until it stops, or until it has spent this much gas since the start.
    pub fn run(&mut self, gas_limit: u64) -> Result<Exit> {
        let gas = gas_limit.saturating_sub(self.spent_gas);
        self.vm.set_gas(gas);
        let exit = self.vm.run()?;
        self.spent_gas += gas - self.vm.gas();
        Ok(exit)
    }

    pub fn arg(&self, n: usize) -> u64 {
        self.vm.registers()[Reg::A0 as usize + n]
    }

    pub fn ret(&mut self, value: u64) {
        self.set_reg(Reg::A0, value);
    }

    pub fn bytes(&mut self, address: u64, len: u64) -> Result<Vec<u8>> {
        if len > MAX_OUTPUT {
            bail!("the program sends {len} bytes in one call: the limit is {MAX_OUTPUT}");
        }
        self.touch(address, len as usize, Access::Read).map_err(|_| anyhow!("invalid buffer: {len} bytes at {address:#x}"))?;
        self.package.bytes += len;
        let mut bytes = vec![0; len as usize];
        if !self.vm.read(address, &mut bytes) {
            bail!("the program passed an invalid buffer: {len} bytes at {address:#x}");
        }
        Ok(bytes)
    }

    /// Gives the program the page it faulted on. False if the page is not the program's.
    pub fn page_in(&mut self, address: usize) -> bool {
        let page = address / PAGE * PAGE;
        if !self.owned.iter().any(|range| range.contains(&page)) {
            return false;
        }
        if self.vm.allows(page, PAGE, Access::Read) {
            return false;
        }
        let constant = self.read_only.contains(&page);
        self.vm.set_access(page / PAGE, 1, if constant { Access::Read } else { Access::ReadWrite });
        self.in_use.insert(page);
        match (constant, self.known.insert(page)) {
            (true, _) => self.package.constant_pages += 1,
            (false, true) => self.package.new_pages += 1,
            (false, false) => self.package.old_pages += 1,
        }
        self.package.peak = self.package.peak.max(self.package.resident());
        true
    }

    /// Ends the work package: the next one has to bring in again every page it touches.
    pub fn end_package(&mut self) -> Package {
        for page in self.in_use.drain() {
            self.vm.set_access(page / PAGE, 1, Access::None);
        }
        let held = self.known.iter().filter(|page| !self.read_only.contains(page)).count() as u64;
        std::mem::replace(&mut self.package, Package { held, peak: held, ..Package::default() })
    }

    fn touch(&mut self, address: u64, len: usize, access: Access) -> Result<(), MachineError> {
        if len == 0 { return Ok(()); }
        if address.checked_add(len as u64).is_none_or(|end| end > 1 << 32) {
            return Err(MachineError::BadAddress);
        }
        for page in pages(address as usize, len).step_by(PAGE) {
            if !self.vm.allows(page, PAGE, access) && (!self.page_in(page) || !self.vm.allows(page, PAGE, access)) {
                return Err(MachineError::BadAddress);
            }
        }
        Ok(())
    }

    pub fn alloc(&mut self, size: u64) -> u64 {
        let Some(size) = (size as usize).max(1).checked_next_multiple_of(PAGE) else { return 0 };
        let address = if let Some(i) = self.free.iter().position(|r| r.len() >= size) {
            let address = self.free[i].start;
            self.free[i].start += size;
            if self.free[i].is_empty() { self.free.swap_remove(i); }
            address
        } else {
            if size > self.heap_limit.saturating_sub(self.heap_end) { return 0; }
            self.heap_end += size;
            self.heap_end - size
        };
        self.owned.push(address..address + size);
        address as u64
    }

    pub fn free(&mut self, address: u64, size: u64) {
        let start = address as usize;
        let Some(end) = start.checked_add(size as usize).and_then(|n| n.checked_next_multiple_of(PAGE)) else { return };
        if size == 0 || start % PAGE != 0 || start < self.heap_start || start >= self.heap_end { return; }
        // munmap may cut a hole in a mapping, span several allocations or repeat an earlier unmap.
        // The same table tracks the stack above the heap. It is never a free list candidate.
        for range in unmap(&mut self.owned, start..end.min(self.heap_end)) {
            for page in range.clone().step_by(PAGE) {
                if self.known.remove(&page) {
                    self.vm.zero(page / PAGE, 1);
                    self.vm.set_access(page / PAGE, 1, Access::None);
                    self.package.released += 1;
                    self.package.freed_pages += u64::from(self.in_use.remove(&page));
                }
            }
            self.free.push(range);
        }
    }

    fn read<const N: usize>(&mut self, address: u64) -> Result<[u8; N], MachineError> {
        let mut bytes = [0; N];
        self.touch(address, N, Access::Read)?;
        if self.vm.read(address, &mut bytes) { Ok(bytes) } else { Err(MachineError::BadAddress) }
    }
}

impl Machine for Guest {
    fn reg(&self, name: Reg) -> u64 {
        self.vm.registers()[name as usize]
    }
    fn set_reg(&mut self, name: Reg, value: u64) {
        self.vm.set_register(name as usize, value);
    }
    fn read_u64(&mut self, address: u64) -> Result<u64, MachineError> {
        self.read(address).map(u64::from_le_bytes)
    }
    fn read_u32(&mut self, address: u64) -> Result<u32, MachineError> {
        self.read(address).map(u32::from_le_bytes)
    }
    fn read_u16(&mut self, address: u64) -> Result<u16, MachineError> {
        self.read(address).map(u16::from_le_bytes)
    }
    fn read_u8(&mut self, address: u64) -> Result<u8, MachineError> {
        self.read(address).map(u8::from_le_bytes)
    }
    fn read_memory_into(&mut self, address: u64, buffer: &mut [u8]) -> Result<(), MachineError> {
        self.package.bytes += buffer.len() as u64;
        self.touch(address, buffer.len(), Access::Read)?;
        if self.vm.read(address, buffer) { Ok(()) } else { Err(MachineError::BadAddress) }
    }
    fn write_u64(&mut self, address: u64, value: u64) -> Result<(), MachineError> {
        self.write_memory(address, &value.to_le_bytes())
    }
    fn write_u32(&mut self, address: u64, value: u32) -> Result<(), MachineError> {
        self.write_memory(address, &value.to_le_bytes())
    }
    fn write_u16(&mut self, address: u64, value: u16) -> Result<(), MachineError> {
        self.write_memory(address, &value.to_le_bytes())
    }
    fn write_u8(&mut self, address: u64, value: u8) -> Result<(), MachineError> {
        self.write_memory(address, &[value])
    }
    fn write_memory(&mut self, address: u64, slice: &[u8]) -> Result<(), MachineError> {
        self.package.bytes += slice.len() as u64;
        self.touch(address, slice.len(), Access::ReadWrite)?;
        if self.vm.write(address, slice) { Ok(()) } else { Err(MachineError::BadAddress) }
    }
}

/// The whole pages that hold these bytes.
fn pages(address: usize, len: usize) -> Range<usize> {
    address / PAGE * PAGE..(address + len).next_multiple_of(PAGE)
}

/// A .corevm file is the metadata, preceded by its length, and then the program blob.
fn strip_metadata(file: &[u8]) -> Result<&[u8]> {
    const MAGIC: &[u8] = b"PVM\0";
    if file.starts_with(MAGIC) {
        return Ok(file);
    }
    let Some(start) = file.windows(MAGIC.len()).take(4096).position(|w| w == MAGIC) else {
        bail!("not a CoreVM program");
    };
    Ok(&file[start..])
}

/// Return only the intersections that were still mapped. Keep both surviving ends.
fn unmap(owned: &mut Vec<Range<usize>>, request: Range<usize>) -> Vec<Range<usize>> {
    let mut removed = Vec::new();
    let mut tails = Vec::new();
    owned.retain_mut(|range| {
        let overlap = range.start.max(request.start)..range.end.min(request.end);
        if overlap.is_empty() { return true; }
        if overlap.end < range.end { tails.push(overlap.end..range.end); }
        range.end = overlap.start;
        removed.push(overlap);
        range.start < range.end
    });
    owned.extend(tails);
    removed
}

#[test]
fn partial_and_repeated_unmap() {
    let mut owned = vec![1..5, 6..8];
    assert_eq!(unmap(&mut owned, 2..3), [2..3]);
    assert!(unmap(&mut owned, 2..3).is_empty());
    assert_eq!(unmap(&mut owned, 4..7), [6..7, 4..5]);
    assert_eq!(owned, [1..2, 3..4, 7..8]);
}
