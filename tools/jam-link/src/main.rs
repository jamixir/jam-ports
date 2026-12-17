use anyhow::{anyhow, Context, Result};
use clap::Parser;
use jam_program_blob_common::{write_metadata, ConventionalMetadata, CrateInfo};
use object::elf::{FileHeader64, Rela64, SHT_SYMTAB};
use object::elf::{R_RISCV_64, R_RISCV_CALL_PLT, R_RISCV_GOT_HI20, R_RISCV_HI20, R_RISCV_LO12_I, R_RISCV_LO12_S, R_RISCV_PCREL_LO12_I};
use object::read::elf::{FileHeader, Rela, SectionHeader, Sym};
use object::{LittleEndian as LE, Object, ObjectSection, ObjectSymbol, SectionIndex, SectionKind};
use polkavm_linker::{program_from_elf, Config, TargetInstructionSet};
use std::collections::HashSet;
use std::mem::size_of;
use std::path::PathBuf;

const TRAP: u32 = 0xc000_1073;

/// Turns the ELF file made by jam-cc into a program that CoreVM can run.
#[derive(Parser)]
struct Options {
    #[arg(short, long)]
    output: PathBuf,
    #[arg(long, default_value = "guest")]
    name: String,
    #[arg(long = "program-version", default_value = "0.0.0")]
    version: String,
    #[arg(long, default_value = "")]
    license: String,
    #[arg(long)]
    author: Vec<String>,
    /// Stack size in bytes
    #[arg(long, default_value_t = 1 << 20)]
    stack: u32,
    /// Keeps function names and line numbers, for jam-run --profile
    #[arg(short = 'g', long)]
    debug: bool,
    input: PathBuf,
}

fn main() -> Result<()> {
    let options = Options::parse();
    let mut elf = std::fs::read(&options.input).with_context(|| options.input.display().to_string())?;
    replace_instructions(&mut elf)?;
    clear_weak_references(&mut elf)?;
    write_stack_size(&mut elf, options.stack)?;
    let mut config = Config::default();
    config.set_strip(!options.debug).set_min_stack_size(options.stack);
    // A JAM node only runs the JamV1 instruction set
    let program = program_from_elf(config, TargetInstructionSet::JamV1, &elf).map_err(|e| anyhow!("{e}"))?;
    let info = ConventionalMetadata::Info(CrateInfo {
        name: options.name,
        version: options.version,
        license: options.license,
        authors: options.author,
    });
    let mut file = Vec::new();
    write_metadata(&info, &mut file).map_err(|e| anyhow!(e))?;
    file.extend(program);
    std::fs::write(&options.output, file)?;
    Ok(())
}

/// Replaces what the linker refuses:
/// - loads and stores at address 0, which compilers leave in paths that cannot happen. In the PVM an access
///   below 2^16 ends the program, so a trap in its place does the same;
/// - reads of the counters of cycles, time and instructions. The PVM has none, so they are 0.
fn replace_instructions(elf: &mut [u8]) -> Result<()> {
    let file = object::File::parse(&*elf)?;
    let mut found = Vec::new();
    for section in file.sections().filter(|s| s.kind() == SectionKind::Text) {
        let linked: HashSet<u64> = section.relocations().map(|(address, _)| address).collect();
        let (start, code) = (section.file_range().context("no code")?.0, section.data()?);
        let mut at = 0;
        while at + 4 <= code.len() {
            let instruction = u32::from_le_bytes(code[at..at + 4].try_into()?);
            let (opcode, base, csr) = (instruction & 0x7f, instruction >> 15 & 31, instruction >> 20);
            let is_linked = linked.contains(&(section.address() + at as u64));
            if matches!(opcode, 0x03 | 0x23 | 0x2f) && base == 0 && !is_linked {
                found.push((start as usize + at, TRAP));
            } else if opcode == 0x73 && base == 0 && matches!((instruction >> 12) & 7, 2 | 3 | 6 | 7) && matches!(csr, 0xc00..=0xc02) {
                found.push((start as usize + at, load_zero(instruction)));
            }
            at += if instruction & 3 == 3 { 4 } else { 2 };
        }
    }
    for (at, new) in found {
        elf[at..at + 4].copy_from_slice(&new.to_le_bytes());
    }
    Ok(())
}

/// Tells the program how large its stack is: drivers/jam/syscall.c answers getrlimit with it
fn write_stack_size(elf: &mut [u8], size: u32) -> Result<()> {
    let file = object::File::parse(&*elf)?;
    let Some(symbol) = file.symbols().find(|s| s.name() == Ok("jam_stack_size")) else { return Ok(()) };
    let section = file.section_by_index(symbol.section_index().context("jam_stack_size has no section")?)?;
    let start = section.file_range().context("jam_stack_size has no value")?.0;
    let at = (symbol.address() - section.address() + start) as usize;
    let size = size.checked_next_multiple_of(4096).context("the stack is too large")?;
    elf.get_mut(at..at + 4).context("jam_stack_size is outside the file")?.copy_from_slice(&size.to_le_bytes());
    Ok(())
}

/// li rd, 0, for the rd of another instruction
fn load_zero(instruction: u32) -> u32 {
    instruction & 0xf80 | 0x13
}

/// The address of a weak symbol that nobody defines is 0, but the linker refuses such symbols. Here
/// the code that loads the address gets a 0, the code that calls it a trap, and the linker sees neither.
fn clear_weak_references(elf: &mut [u8]) -> Result<()> {
    let original = elf.to_vec();
    let sections = FileHeader64::<LE>::parse(&*original)?.sections(LE, &*original)?;
    let symbols = sections.symbols(LE, &*original, SHT_SYMTAB)?;
    for table in sections.iter() {
        let Some((relocations, _)) = table.rela(LE, &*original)? else { continue };
        let section = sections.section(SectionIndex(table.sh_info(LE) as usize))?;
        let is_missing = |relocation: &Rela64<LE>| {
            let symbol = relocation.symbol(LE, false).and_then(|index| symbols.symbol(index).ok());
            symbol.is_some_and(|symbol| symbol.is_weak() && symbol.is_undefined(LE))
        };
        // The second half of a load refers to the address of the first
        let loads: HashSet<u64> = relocations
            .iter()
            .filter(|r| r.r_type(LE, false) == R_RISCV_GOT_HI20 && is_missing(r))
            .map(|r| r.r_offset(LE))
            .collect();
        for (i, relocation) in relocations.iter().enumerate() {
            let Some(symbol) = relocation.symbol(LE, false) else { continue };
            let offset = relocation.r_offset(LE).checked_sub(section.sh_addr(LE)).context("relocation before section")?;
            let at = offset.checked_add(section.sh_offset(LE)).context("invalid relocation offset")? as usize;
            let load = || -> Result<u32> {
                let bytes = original.get(at..).and_then(|s| s.get(..4)).context("truncated load")?;
                Ok(load_zero(u32::from_le_bytes(bytes.try_into()?)))
            };
            let new: &[u32] = match relocation.r_type(LE, false) {
                R_RISCV_PCREL_LO12_I if loads.contains(&symbols.symbol(symbol)?.st_value(LE)) => &[load()?],
                R_RISCV_GOT_HI20 if is_missing(relocation) => &[load()?],
                R_RISCV_CALL_PLT if is_missing(relocation) => &[TRAP, TRAP],
                R_RISCV_64 if is_missing(relocation) => &[0, 0],
                // Already the right numbers
                R_RISCV_HI20 | R_RISCV_LO12_I | R_RISCV_LO12_S if is_missing(relocation) => &[],
                _ => continue,
            };
            if offset > section.sh_size(LE) || section.sh_size(LE) - offset < (new.len() * 4) as u64
                || at > elf.len() || elf.len() - at < new.len() * 4 {
                anyhow::bail!("relocation outside its section");
            }
            for (word, place) in new.iter().zip((at..).step_by(4)) {
                elf[place..place + 4].copy_from_slice(&word.to_le_bytes());
            }
            let entry = table.sh_offset(LE) as usize + i * size_of::<Rela64<LE>>();
            elf[entry + 8..entry + 16].fill(0);
        }
    }
    Ok(())
}
