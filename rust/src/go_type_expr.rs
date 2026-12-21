//! usage 형 이름이 Go 형 표현인지 보는 작은 파서(Go `parser.ParseExpr` + `isTypeExpr` 대응).
//!
//! usage 형 이름은 언어와 상관없이 Go 형 이름이다(TANGDOWN 문서가 언어를 바꿔도 그대로 돌게).
//! Go 표현식 문법 전체가 아니라 형 모양만 받는다: 이름, 한정 이름(`a.B`), `*T`, `[]T`, `[N]T`,
//! `map[K]V`, `chan T`, `func(...) ...`, `interface{...}`, `struct{...}`, 제네릭(`G[A, B]`).
//! 괄호식(`(T)`)은 Go `isTypeExpr`처럼 맨 위에서 형이 아니다.

#[derive(Debug, Clone, PartialEq)]
enum Tok {
    Ident(String),
    Num,
    Punct(&'static str),
}

fn lex(s: &str) -> Option<Vec<Tok>> {
    let cs: Vec<char> = s.chars().collect();
    let mut out = Vec::new();
    let mut i = 0;
    while i < cs.len() {
        let c = cs[i];
        if c.is_whitespace() {
            i += 1;
            continue;
        }
        if c.is_alphabetic() || c == '_' {
            let st = i;
            while i < cs.len() && (cs[i].is_alphanumeric() || cs[i] == '_') {
                i += 1;
            }
            out.push(Tok::Ident(cs[st..i].iter().collect()));
            continue;
        }
        if c.is_ascii_digit() {
            while i < cs.len() && (cs[i].is_ascii_alphanumeric() || cs[i] == '_') {
                i += 1;
            }
            out.push(Tok::Num);
            continue;
        }
        let rest: String = cs[i..cs.len().min(i + 3)].iter().collect();
        let p: &'static str = if rest.starts_with("...") {
            "..."
        } else if rest.starts_with("<-") {
            "<-"
        } else {
            match c {
                '*' => "*",
                '[' => "[",
                ']' => "]",
                '(' => "(",
                ')' => ")",
                '{' => "{",
                '}' => "}",
                '.' => ".",
                ',' => ",",
                ';' => ";",
                _ => return None,
            }
        };
        i += p.len();
        out.push(Tok::Punct(p));
    }
    Some(out)
}

struct P {
    toks: Vec<Tok>,
    pos: usize,
}

impl P {
    fn peek(&self) -> Option<&Tok> {
        self.toks.get(self.pos)
    }
    fn is(&self, p: &str) -> bool {
        matches!(self.peek(), Some(Tok::Punct(x)) if *x == p)
    }
    fn is_kw(&self, k: &str) -> bool {
        matches!(self.peek(), Some(Tok::Ident(x)) if x == k)
    }
    fn eat(&mut self, p: &str) -> Option<()> {
        if self.is(p) {
            self.pos += 1;
            Some(())
        } else {
            None
        }
    }
    fn ident(&mut self) -> Option<String> {
        match self.peek() {
            Some(Tok::Ident(x)) => {
                let x = x.clone();
                self.pos += 1;
                Some(x)
            }
            _ => None,
        }
    }

    /// 형 하나. 안쪽에서는 괄호식 `(T)`도 받는다.
    fn ty(&mut self) -> Option<()> {
        if self.eat("(").is_some() {
            self.ty()?;
            return self.eat(")");
        }
        self.top()
    }

    /// 맨 위 형(괄호식 제외).
    fn top(&mut self) -> Option<()> {
        if self.eat("*").is_some() {
            return self.ty();
        }
        if self.eat("<-").is_some() {
            if !self.is_kw("chan") {
                return None;
            }
            self.pos += 1;
            return self.ty();
        }
        if self.eat("[").is_some() {
            if self.eat("]").is_some() {
                return self.ty();
            }
            if self.eat("...").is_none() {
                match self.peek() {
                    Some(Tok::Num) => self.pos += 1,
                    Some(Tok::Ident(_)) => self.qualified()?,
                    _ => return None,
                }
            }
            self.eat("]")?;
            return self.ty();
        }
        match self.peek() {
            Some(Tok::Ident(k)) if k == "map" => {
                self.pos += 1;
                self.eat("[")?;
                self.ty()?;
                self.eat("]")?;
                self.ty()
            }
            Some(Tok::Ident(k)) if k == "chan" => {
                self.pos += 1;
                let _ = self.eat("<-");
                self.ty()
            }
            Some(Tok::Ident(k)) if k == "func" => {
                self.pos += 1;
                self.params()?;
                self.result()
            }
            Some(Tok::Ident(k)) if k == "interface" || k == "struct" => {
                self.pos += 1;
                self.braces()
            }
            Some(Tok::Ident(_)) => {
                self.qualified()?;
                if self.eat("[").is_some() {
                    self.ty()?;
                    while self.eat(",").is_some() {
                        if self.is("]") {
                            break;
                        }
                        self.ty()?;
                    }
                    self.eat("]")?;
                }
                Some(())
            }
            _ => None,
        }
    }

    fn qualified(&mut self) -> Option<()> {
        self.ident()?;
        while self.eat(".").is_some() {
            self.ident()?;
        }
        Some(())
    }

    /// `{ ... }` — 중괄호 균형만 본다.
    fn braces(&mut self) -> Option<()> {
        self.eat("{")?;
        let mut depth = 1;
        while depth > 0 {
            match self.peek()? {
                Tok::Punct("{") => depth += 1,
                Tok::Punct("}") => depth -= 1,
                _ => {}
            }
            self.pos += 1;
        }
        Some(())
    }

    /// `( [이름] [...]형, ... )`.
    fn params(&mut self) -> Option<()> {
        self.eat("(")?;
        while !self.is(")") {
            // 이름 다음에 형이 오면 이름을 건너뛴다.
            if matches!(self.peek(), Some(Tok::Ident(_))) {
                let save = self.pos;
                self.pos += 1;
                let named = !(self.is(",") || self.is(")") || self.is("."));
                if !named {
                    self.pos = save;
                }
            }
            let _ = self.eat("...");
            self.ty()?;
            if self.eat(",").is_none() {
                break;
            }
        }
        self.eat(")")
    }

    fn result(&mut self) -> Option<()> {
        match self.peek() {
            None | Some(Tok::Punct(")" | "]" | "," | "}" | ";")) => Some(()),
            Some(Tok::Punct("(")) => self.params(),
            _ => self.ty(),
        }
    }
}

/// `s`가 Go 형 모양 표현인지(Go `parser.ParseExpr` 성공 + `isTypeExpr`).
pub(crate) fn is_go_type_expr(s: &str) -> bool {
    let Some(toks) = lex(s) else {
        return false;
    };
    let mut p = P { toks, pos: 0 };
    p.top().is_some() && p.pos == p.toks.len()
}

#[cfg(test)]
mod tests {
    use super::*;

    // is_type_expr_test.go
    #[test]
    fn test_is_type_expr() {
        for (src, want) in [
            ("int64", true),
            ("time.Time", true),
            ("*T", true),
            ("[]byte", true),
            ("[2]int", true),
            ("map[string]any", true),
            ("chan int", true),
            ("func() error", true),
            ("interface{}", true),
            ("struct{}", true),
            ("List[int]", true),
            ("Pair[int, string]", true),
            ("map[string]map[string]any", true),
            ("[]map[string]any", true),
            ("*DiscountSpec", true),
            ("1", false),
            ("a + b", false),
            ("f()", false),
            ("(int)", false),
            ("[[", false),
            ("", false),
            ("1+2", false),
        ] {
            assert_eq!(is_go_type_expr(src), want, "{src:?}");
        }
    }
}
