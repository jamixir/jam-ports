//! Gas per function, and the calls that led to a crash, from the line information that jam-link -g keeps.
//!
//! The PVM's interface has no single step. It charges a block of instructions when it enters it, so with the
//! gas of one block at a time it stops at the start of the next one.

use crate::guest::Guest;
use crate::pvm::Exit;
use anyhow::Result;
use polkakernel::Reg;
use polkavm_common::program::{ProgramBlob, ProgramCounter};
use std::collections::HashMap;

pub struct Profile {
    /// Where the last instruction of each block is, and the one after it
    ends: Vec<(u64, u64)>,
    costs: HashMap<u64, u64>,
    gas_by_block: HashMap<u64, u64>,
    calls: Vec<Call>,
    last: u64,
    /// It stopped inside a block that is already paid
    paid: bool,
}

struct Call {
    from: u64,
    return_to: u64,
    stack: u64,
}

impl Profile {
    pub fn new(blob: &ProgramBlob) -> Self {
        let ends = blob
            .instructions()
            .filter(|i| i.kind.starts_new_basic_block())
            .map(|i| (i.offset.0.into(), i.next_offset.0.into()))
            .collect();
        Self { ends, costs: HashMap::new(), gas_by_block: HashMap::new(), calls: Vec::new(), last: 0, paid: false }
    }

    /// The same as Guest::run, but it takes note of every block
    pub fn run(&mut self, guest: &mut Guest, gas_limit: u64) -> Result<Exit> {
        loop {
            let (start, before) = (guest.vm.pc(), guest.spent_gas);
            let mut cost = if self.paid { 0 } else { self.costs.get(&start).copied().unwrap_or(1) };
            let exit = loop {
                if before + cost > gas_limit {
                    return Ok(Exit::OutOfGas);
                }
                let exit = guest.run(before + cost)?;
                if self.paid || guest.spent_gas > before {
                    break exit;
                }
                cost += 1; // the first time here: look for the cost of this block
            };
            if cost > 0 {
                self.costs.insert(start, cost);
                *self.gas_by_block.entry(start).or_default() += cost;
            }
            let end = self.ends.partition_point(|&(last, _)| last < start);
            let (last, next) = self.ends.get(end).copied().unwrap_or((start, start));
            self.paid = matches!(exit, Exit::Fault { .. } | Exit::HostCall { .. });
            // After a panic the PVM does not say where it was. A trap is always the last of its block
            self.last = if self.paid { guest.vm.pc() } else { last };
            if exit != Exit::OutOfGas {
                return Ok(exit);
            }
            self.follow(guest, last, next);
        }
    }

    /// Takes note of a call or a return at the end of a block
    fn follow(&mut self, guest: &Guest, from: u64, next: u64) {
        let now = guest.vm.pc();
        if now == next {
            return;
        }
        // A call leaves in RA the place to return to: 2 for the first of the jump table, 4 for the second...
        let registers = guest.vm.registers();
        let [return_address, stack] = [Reg::RA, Reg::SP].map(|reg| registers[reg as usize]);
        let index = (return_address / 2).checked_sub(1).and_then(|i| u32::try_from(i).ok());
        let return_to = index.and_then(|i| guest.blob.jump_table().get_by_index(i)).map(|pc| u64::from(pc.0));
        if self.calls.last().is_some_and(|call| call.return_to == now) {
            self.calls.pop();
        } else if return_to == Some(next) {
            while self.calls.last().is_some_and(|call| call.stack <= stack) {
                self.calls.pop(); // left with longjmp
            }
            self.calls.push(Call { from, return_to: next, stack });
        }
    }

    pub fn print(&self, blob: &ProgramBlob, top: usize) {
        let mut by_function: HashMap<String, u64> = HashMap::new();
        for (&block, &gas) in &self.gas_by_block {
            let (name, _) = function_at(blob, block).unwrap_or(("(no debug information)".into(), None));
            *by_function.entry(name).or_default() += gas;
        }
        let total: u64 = by_function.values().sum();
        let mut rows: Vec<_> = by_function.into_iter().collect();
        rows.sort_by_key(|(_, gas)| std::cmp::Reverse(*gas));
        eprintln!("\n  gas%   function");
        for (name, gas) in rows.into_iter().take(top) {
            eprintln!("{:6.2}   {name}", gas as f64 * 100.0 / total.max(1) as f64);
        }
    }

    /// Where the program is and the calls that took it there
    pub fn print_calls(&self, blob: &ProgramBlob, top: usize) {
        eprintln!("\n  it stopped in");
        for pc in std::iter::once(self.last).chain(self.calls.iter().rev().map(|call| call.from)).take(top) {
            let (name, line) = function_at(blob, pc).unwrap_or(("(no debug information)".into(), None));
            eprintln!("    {name}  {}", line.unwrap_or_default());
        }
    }
}

/// The function, and its file and line if they are known
fn function_at(blob: &ProgramBlob, pc: u64) -> Option<(String, Option<String>)> {
    let pc = ProgramCounter(pc as u32);
    let mut lines = blob.get_debug_line_program_at(pc).ok()??;
    while let Some(region) = lines.run().ok()? {
        if region.instruction_range().contains(&pc) {
            let function = region.frames().last()?;
            let line = function.location().ok().flatten().map(|line| line.to_string().escape_debug().to_string());
            return Some((function.full_name().ok()?.to_string().escape_debug().to_string(), line));
        }
    }
    None
}
