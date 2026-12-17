//! The program's files: a read-only copy of a directory, as CoreVM gives them.

use anyhow::{bail, Context, Result};
use polkakernel::{write_dir_entry, Error, Metadata, SeekFrom};
use std::collections::BTreeMap;
use std::ffi::{CStr, CString};
use std::path::Path;
use std::rc::Rc;

/// They are all kept in memory. It also stops at links that go round
const MAX_BYTES: u64 = 1 << 30;
const MAX_FILES: usize = 100_000;
const ENOENT: Error = Error(2);
const EISDIR: Error = Error(21);
const ENOTDIR: Error = Error(20);
const EINVAL: Error = Error(22);

#[derive(Clone)]
enum Node {
    File(Rc<Vec<u8>>),
    Directory(Rc<Vec<CString>>),
}

#[derive(Default)]
pub struct Files {
    nodes: BTreeMap<Vec<u8>, Node>,
}

pub struct Fd {
    node: Node,
    position: u64,
}

impl Files {
    pub fn load(root: &Path) -> Result<Self> {
        let mut files = Self::default();
        let root = root.canonicalize().with_context(|| root.display().to_string())?;
        files.add(&root, &root, Vec::new(), &mut 0)?;
        Ok(files)
    }

    /// The program sees only what is inside the root: a link to another place may be there by mistake, or to steal
    fn add(&mut self, root: &Path, path: &Path, name: Vec<u8>, total: &mut u64) -> Result<()> {
        let shown = || path.display().to_string();
        if !path.canonicalize().with_context(shown)?.starts_with(root) {
            bail!("{} is a link to a place outside {}", path.display(), root.display());
        }
        let metadata = path.metadata().with_context(shown)?;
        if !metadata.is_dir() && !metadata.is_file() {
            bail!("{} is not a file or a directory", path.display());
        }
        *total += metadata.len();
        if *total > MAX_BYTES || self.nodes.len() >= MAX_FILES {
            bail!("{} has too many files: the limits are {} MB and {MAX_FILES} files", root.display(), MAX_BYTES >> 20);
        }
        let node = if metadata.is_dir() {
            let mut names = Vec::new();
            for entry in std::fs::read_dir(path).with_context(shown)? {
                let entry = entry?;
                let file_name = entry.file_name().into_encoded_bytes();
                self.add(root, &entry.path(), [&name[..], b"/", &file_name].concat(), total)?;
                names.push(CString::new(file_name)?);
            }
            names.sort();
            Node::Directory(names.into())
        } else {
            Node::File(std::fs::read(path).with_context(shown)?.into())
        };
        self.nodes.insert(name, node);
        Ok(())
    }

    pub fn open(&self, path: &CStr) -> Result<Fd, Error> {
        Ok(Fd { node: self.find(path)?.1.clone(), position: 0 })
    }

    pub fn metadata(&self, path: &CStr) -> Result<Metadata, Error> {
        const S_IFDIR: u32 = 0o040000;
        const S_IFREG: u32 = 0o100000;
        let (id, node) = self.find(path)?;
        let (size, mode) = match node {
            Node::File(data) => (data.len() as u64, S_IFREG | 0o444),
            Node::Directory(_) => (0, S_IFDIR | 0o555),
        };
        Ok(Metadata { id, size, mode, block_size: 4096 })
    }

    /// The program starts in the root directory: "a", "./a" and "/a" are the same file.
    fn find(&self, path: &CStr) -> Result<(u64, &Node), Error> {
        let parts = path.to_bytes().split(|&b| b == b'/').filter(|part| !part.is_empty() && *part != b".");
        let name: Vec<u8> = parts.flat_map(|part| [b"/", part].concat()).collect();
        let id = self.nodes.range(..name.clone()).count() as u64 + 1;
        Ok((id, self.nodes.get(&name).ok_or(ENOENT)?))
    }
}

impl Fd {
    pub fn seek(&mut self, from: SeekFrom) -> Result<u64, Error> {
        let size = match &self.node {
            Node::File(data) => data.len() as u64,
            Node::Directory(_) => 0,
        };
        let position = match from {
            SeekFrom::Start(offset) => Some(offset),
            SeekFrom::End(offset) => size.checked_add_signed(offset),
            SeekFrom::Current(offset) => self.position.checked_add_signed(offset),
        };
        self.position = position.ok_or(EINVAL)?;
        Ok(self.position)
    }

    pub fn read(&mut self, buffer: &mut [u8]) -> Result<usize, Error> {
        let Node::File(data) = &self.node else { return Err(EISDIR) };
        let rest = data.get(self.position as usize..).unwrap_or_default();
        let len = rest.len().min(buffer.len());
        buffer[..len].copy_from_slice(&rest[..len]);
        self.position += len as u64;
        Ok(len)
    }

    pub fn read_dir(&mut self, buffer: &mut [u8]) -> Result<usize, Error> {
        let Node::Directory(names) = &self.node else { return Err(ENOTDIR) };
        let mut written = 0;
        for name in names.iter().skip(self.position as usize) {
            match write_dir_entry(self.position + 1, name, &mut buffer[written..]) {
                Ok(len) => written += len,
                Err(_) if written == 0 => return Err(EINVAL),
                Err(_) => break,
            }
            self.position += 1;
        }
        Ok(written)
    }
}
