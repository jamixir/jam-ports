use std::collections::{BTreeMap, HashMap};
use std::io::{BufRead, Write};
use std::sync::{mpsc, Arc, Mutex};
use std::time::{Duration, Instant};
fn main() {
    println!("hello {:?}", std::env::args().skip(1).collect::<Vec<_>>());
    let mut words = HashMap::new();
    for w in "a b a c b a".split(' ') { *words.entry(w).or_insert(0) += 1; }
    println!("{:?}", words.iter().collect::<BTreeMap<_, _>>());
    println!("float {:.6} {}", (2.0f64).sqrt() * 1.5f64.sin(), 0.1 + 0.2);
    std::fs::create_dir_all("out").unwrap();
    std::fs::File::create("out/x.txt").unwrap().write_all(b"one\ntwo\n").unwrap();
    for l in std::io::BufReader::new(std::fs::File::open("out/x.txt").unwrap()).lines() { println!("file {}", l.unwrap()); }
    let mut names: Vec<_> = std::fs::read_dir("out").unwrap().map(|e| e.unwrap().file_name()).collect(); names.sort();
    println!("{names:?} {}", std::fs::metadata("out/x.txt").unwrap().len());
    let t = Instant::now(); std::thread::sleep(Duration::from_millis(50)); println!("slept {}", t.elapsed() >= Duration::from_millis(50));
    let total = Arc::new(Mutex::new(0)); let (tx, rx) = mpsc::channel();
    let hs: Vec<_> = (0..4).map(|i| { let (t, tx) = (total.clone(), tx.clone()); std::thread::spawn(move || { *t.lock().unwrap() += i; tx.send(i * 10).unwrap(); i }) }).collect();
    drop(tx);
    let joined: i32 = hs.into_iter().map(|h| h.join().unwrap()).sum();
    let mut got: Vec<i32> = rx.iter().collect(); got.sort();
    println!("threads {} {joined} {got:?}", total.lock().unwrap());
    println!("missing: {}", std::fs::File::open("nope").unwrap_err());
    std::process::exit(3);
}
