//! What a run would be on the network, where it happens in pieces. Each work package has the gas of
//! one refine, and CoreVM spends part of it to bring the program and its memory in, answer its calls
//! and export what it changed and showed.
//!
//! The costs were measured on corevm 0.2.0: 288 packages of three programs, in the builder's trace.
//! The start of a package comes out within 1.5%, its end within 1% on average.

use crate::guest::Guest;
use anyhow::{bail, Result};

const START: u64 = 600_000;
const PROGRAM_BYTE: u64 = 20;
const END: u64 = 24_300_000;
/// A page the program has in memory, whether this package uses it or not
const HELD_PAGE: u64 = 15_800 + 42_000;
const CONSTANT_PAGE: u64 = 33_000;
const NEW_PAGE: u64 = 38_000;
const PAGE_IN: u64 = 312_000;
/// 4 KB that go out: a page that was used, or output
const EXPORT: u64 = 310_000;
const CALL: u64 = 40_000;
const BYTE: u64 = 10;

/// Each work package is for one slot
pub const SLOT_SECONDS: f64 = 6.0;
const SEGMENT_BYTES: u64 = 4104;
const MAX_EXPORTS: u64 = 3072;
/// All the memory of a program goes with each package: 3030 pages worked, 3072 did not
const MAX_HELD: u64 = 3030;

/// What the program did in one package.
#[derive(Default, Clone)]
pub struct Package {
    /// Gas of the program itself
    pub program: u64,
    pub frames: u64,
    pub calls: u64,
    /// Bytes that went through calls
    pub bytes: u64,
    /// Bytes of video, sound and console
    pub output: [u64; 3],
    /// Pages the program had in memory when it started
    pub held: u64,
    pub constant_pages: u64,
    pub new_pages: u64,
    pub old_pages: u64,
    /// Pages it used and then gave back
    pub freed_pages: u64,
    /// Includes pages from earlier packages that were released without paging them in.
    pub released: u64,
    pub peak: u64,
}

impl Package {
    pub fn resident(&self) -> u64 {
        self.held + self.new_pages - self.released
    }

    fn pages_out(&self) -> u64 {
        self.new_pages + self.old_pages - self.freed_pages
    }

    fn segments(&self) -> u64 {
        self.output.iter().map(|bytes| bytes.div_ceil(SEGMENT_BYTES)).sum()
    }

    fn memory(&self) -> u64 {
        self.held * HELD_PAGE
            + self.constant_pages * CONSTANT_PAGE
            + self.new_pages * NEW_PAGE
            + self.old_pages * PAGE_IN
            + self.pages_out() * EXPORT
    }

    fn talk(&self) -> u64 {
        self.calls * CALL + self.bytes * BYTE
    }

    fn export(&self) -> u64 {
        self.segments() * EXPORT
    }

    pub fn check_exports(&self) -> Result<()> {
        if self.pages_out() + self.segments() + 3 > MAX_EXPORTS {
            bail!("one operation exceeds the package limit of {MAX_EXPORTS} export segments");
        }
        Ok(())
    }

    /// No more segments can be exported.
    pub fn is_full(&self) -> bool {
        self.pages_out() + self.segments() + 3 >= MAX_EXPORTS
    }
}

pub struct Network {
    pub refine_gas: u64,
    /// Bytes of the .corevm file
    pub program_size: u64,
    pub done: Vec<Package>,
}

impl Network {
    fn fixed(&self) -> u64 {
        START + self.program_size * PROGRAM_BYTE + END
    }

    /// Gas left for the program itself in a package where this has happened so far.
    pub fn left(&self, p: &Package) -> u64 {
        self.refine_gas.saturating_sub(self.fixed() + p.memory() + p.talk() + p.export())
    }

    /// Ends the package and starts the next one. Fails if the network could not.
    pub fn next_package(&mut self, guest: &mut Guest, package_start: &mut u64) -> Result<()> {
        self.end_package(guest, package_start);
        if self.done.last().is_some_and(|p| p.program == 0) {
            bail!("the program does not advance: CoreVM needs all the gas of a package for itself");
        }
        if guest.package.held > MAX_HELD {
            bail!(
                "the program uses {:.1} MB of memory: with more than 11.8 MB CoreVM cannot go on to the next package",
                guest.package.held as f64 / 256.0
            );
        }
        Ok(())
    }

    pub fn end_package(&mut self, guest: &mut Guest, package_start: &mut u64) {
        let spent = guest.spent_gas;
        let package = guest.end_package();
        self.done.push(Package { program: spent - *package_start, ..package });
        *package_start = spent;
    }

    /// The packages that say how fast it goes: neither the first one, which loads the program, nor
    /// the last, which the end of the run cut short, unless there are no others.
    fn typical(&self) -> &[Package] {
        match self.done.len() {
            0..=2 => &self.done,
            n => &self.done[1..n - 1],
        }
    }

    pub fn list(&self) {
        eprintln!("\npackage  frames  pages  output KB  program gas");
        for (i, p) in self.done.iter().enumerate() {
            let output = p.segments() * SEGMENT_BYTES / 1024;
            eprintln!("{:7}  {:6}  {:5}  {output:9}  {:>11}", i + 1, p.frames, p.pages_out(), crate::thousands(p.program));
        }
    }

    pub fn report(&self, frames_per_second: Option<u32>) {
        let packages = self.typical();
        let n = packages.len().max(1) as u64;
        let sum = |part: fn(&Package) -> u64| packages.iter().map(part).sum::<u64>();
        let parts = [
            ("program", sum(|p| p.program)),
            ("memory", sum(Package::memory)),
            ("output", sum(Package::export)),
            ("calls", sum(Package::talk)),
            ("fixed", self.fixed() * n),
        ];
        let total = parts.iter().map(|(_, gas)| gas).sum::<u64>().max(1);
        eprint!("network  {} package(s) of {} gas", self.done.len(), crate::thousands(self.refine_gas));
        if let Some(fps) = frames_per_second.filter(|fps| *fps > 0) {
            let (frames, needed) = (sum(|p| p.frames) as f64 / n as f64, f64::from(fps) * SLOT_SECONDS);
            eprint!(": {frames:.1} frames each, {:.0}% of real time", frames * 100.0 / needed);
        }
        let shares: Vec<String> = parts.iter().map(|(name, gas)| format!("{name} {:.0}%", *gas as f64 * 100.0 / total as f64)).collect();
        eprintln!("\n         {}", shares.join(", "));
        let pages = |part: fn(&Package) -> u64| sum(part) / n;
        eprintln!(
            "         each uses {} of {} pages of memory and exports {} KB of output",
            pages(Package::pages_out),
            self.done.iter().map(|p| p.peak).max().unwrap_or(0),
            pages(Package::segments) * SEGMENT_BYTES / 1024
        );
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn released_pages_are_charged_only_when_touched() {
        let p = Package { held: 5, old_pages: 2, new_pages: 3, freed_pages: 1, released: 3, ..Package::default() };
        assert_eq!(p.resident(), 5);
        assert_eq!(p.pages_out(), 4);
        assert_eq!(p.memory(), 5 * HELD_PAGE + 3 * NEW_PAGE + 2 * PAGE_IN + 4 * EXPORT);
    }

    #[test]
    fn segment_boundary_includes_each_output_stream_and_overhead() {
        let mut p = Package { new_pages: MAX_EXPORTS - 6, output: [1, SEGMENT_BYTES, 0], ..Package::default() };
        assert!(!p.is_full());
        p.output[2] = 1;
        assert!(p.is_full());
        assert!(p.check_exports().is_ok());
        p.output[1] += 1;
        assert!(p.check_exports().is_err());
    }
}
