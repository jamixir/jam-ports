fn third(list: &[u32]) -> u32 {
    list[2]
}

fn main() {
    println!("{}", third(&vec![1; std::env::args().count()]));
}

#[cfg(test)]
mod tests {
    #[test]
    fn finds() {
        assert_eq!(super::third(&[1, 2, 3]), 3);
    }

    #[test]
    fn files() {
        std::fs::write("a", "b").unwrap();
        assert_eq!(std::fs::read_to_string("a").unwrap(), "b");
    }
}
