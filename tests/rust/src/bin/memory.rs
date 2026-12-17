fn main() { let mut v = Vec::new(); loop { v.push(vec![1u8; 100_000]); if v.len() % 25 == 0 { println!("{}", v.len()); } } }
