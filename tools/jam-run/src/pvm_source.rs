//! Where the PVM library is: the one that setup installed, a file, or an address to download it from.

use anyhow::{anyhow, bail, Context, Result};
use std::env::consts::DLL_SUFFIX;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

pub fn find(chosen: Option<&str>, download_again: bool) -> Result<PathBuf> {
    let installed = std::env::current_exe()?.with_file_name("../pvm");
    let path = match chosen {
        None => installed.join(format!("libjamixir_pvm{DLL_SUFFIX}")),
        Some(url) if url.contains("://") => download(url, &installed.join("downloaded"), download_again)?,
        Some(path) => path.into(),
    };
    // A whole path, because the system looks for a bare name in its own directories
    path.canonicalize().map_err(|_| match chosen {
        Some(_) => anyhow!("there is no PVM library at {}", std::path::absolute(&path).unwrap_or(path.clone()).display()),
        None => anyhow!("no PVM is installed: run toolchain/setup.sh tools, or set JAM_PVM to a library with the C interface of JIP-9"),
    })
}

/// Each address is downloaded once, to a directory of its own
fn download(url: &str, downloads: &Path, again: bool) -> Result<PathBuf> {
    let url = file_address(url);
    let directory = downloads.join(directory_name(&url));
    if directory.is_dir() && !again {
        return library_in(&directory, &url);
    }
    let stage = downloads.join(format!(".part.{}", std::process::id()));
    fs::create_dir_all(&stage)?;
    let result = fetch(&url, &stage).and_then(|()| library_in(&stage, &url).map(|_| ()));
    if let Err(error) = result {
        fs::remove_dir_all(&stage)?;
        return Err(error);
    }
    if directory.is_dir() {
        fs::remove_dir_all(&directory)?;
    }
    fs::rename(&stage, &directory)?;
    eprintln!("downloaded {url}");
    library_in(&directory, &url)
}

fn fetch(url: &str, stage: &Path) -> Result<()> {
    let file = stage.join(format!("library{DLL_SUFFIX}"));
    let status = Command::new("curl")
        .args(["-fsSL", "--retry", "3", "--proto", "=https,file", "--proto-redir", "=https", "-o"])
        .arg(&file)
        .arg("--")
        .arg(url)
        .status()
        .context("curl")?;
    if !status.success() {
        bail!("cannot download the PVM from {url}");
    }
    let start = fs::read(&file)?;
    if start.starts_with(&[0x1f, 0x8b]) {
        let archive = stage.join("archive.tar.gz");
        fs::rename(&file, &archive)?;
        if !Command::new("tar").arg("-xzf").arg(&archive).arg("-C").arg(stage).status().context("tar")?.success() {
            bail!("{url} is not a .tar.gz");
        }
    } else if start.trim_ascii_start().starts_with(b"<") {
        bail!("{url} is a web page. Give the address of the library itself");
    }
    Ok(())
}

/// The address of the page that shows a file on GitHub also works
fn file_address(url: &str) -> String {
    match url.strip_prefix("https://github.com/").map(|path| path.splitn(4, '/').collect::<Vec<_>>())  {
        Some(parts) if parts.len() == 4 && parts[2] == "blob" => {
            format!("https://github.com/{}/{}/raw/{}", parts[0], parts[1], parts[3])
        }
        _ => url.into(),
    }
}

/// Two addresses never share a name, not even on a disk that takes A and a for the same letter
fn directory_name(url: &str) -> String {
    let letter = |b: u8| match b {
        b'a'..=b'z' | b'0'..=b'9' | b'.' => char::from(b).to_string(),
        _ => format!("_{b:02x}"),
    };
    url.bytes().map(letter).collect()
}

fn library_in(directory: &Path, url: &str) -> Result<PathBuf> {
    let (mut todo, mut found) = (vec![directory.to_path_buf()], Vec::new());
    while let Some(directory) = todo.pop() {
        for entry in fs::read_dir(directory)? {
            let entry = entry?;
            if entry.file_type()?.is_dir() {
                todo.push(entry.path());
            } else if entry.file_type()?.is_file() && entry.file_name().to_string_lossy().ends_with(DLL_SUFFIX) {
                found.push(entry.path());
            }
        }
    }
    match found.as_slice() {
        [library] => Ok(library.clone()),
        _ => bail!("{url} has {} files that end in {DLL_SUFFIX}, and there has to be one", found.len()),
    }
}

#[test]
fn each_address_has_its_own_directory() {
    let names = ["https://a/lib-1.so", "https://a/lib_1.so", "https://a/LIB-1.so"].map(directory_name);
    assert!(names[0] != names[1] && names[0].to_lowercase() != names[2].to_lowercase());
    assert!(!names[0].contains('/'));
}

#[test]
fn github_pages_become_files() {
    assert_eq!(file_address("https://github.com/a/b/blob/main/x/y.so"), "https://github.com/a/b/raw/main/x/y.so");
    let release = "https://github.com/a/b/releases/download/v1/y.so";
    assert_eq!(file_address(release), release);
}
