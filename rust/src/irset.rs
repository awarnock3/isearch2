//! Result sets (IRSET), with the same scoring and set operations as
//! src/irset.cxx. The floating-point operations are done in the same order
//! as the C++ so scores, and therefore rankings, come out identical.

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct IResult {
    /// 1-based MDT index; 0 means "not in any record".
    pub mdt: u64,
    pub hits: i64,
    pub score: f64,
}

#[derive(Debug, Clone)]
pub struct IrSet {
    pub table: Vec<IResult>,
    pub min_score: f64,
    pub max_score: f64,
    /// The result of a very common word, which searches leave out.
    pub ignored: bool,
}

impl Default for IrSet {
    fn default() -> Self {
        IrSet::new()
    }
}

impl IrSet {
    /// IRSET::Init.
    pub fn new() -> IrSet {
        IrSet { table: Vec::new(), min_score: 999999.0, max_score: 0.0, ignored: false }
    }

    pub fn len(&self) -> usize {
        self.table.len()
    }

    pub fn is_empty(&self) -> bool {
        self.table.is_empty()
    }

    pub fn push(&mut self, r: IResult) {
        self.table.push(r);
    }

    /// IrsetIndexCompare sorts by MDT index, highest first. The order
    /// matters: it is the order scores are summed in ComputeScores.
    pub fn sort_by_index(&mut self) {
        self.table.sort_by(|x, y| y.mdt.cmp(&x.mdt));
    }

    /// IrsetScoreCompare: highest score first, ties by MDT index.
    pub fn sort_by_score(&mut self) {
        self.table.sort_by(|x, y| {
            let d = y.score - x.score;
            if d < 0.0 {
                std::cmp::Ordering::Less
            } else if d == 0.0 {
                x.mdt.cmp(&y.mdt)
            } else {
                std::cmp::Ordering::Greater
            }
        });
        // The highest score so far may be of a document that ANDNOT or AND has
        // removed.
        if let Some(best) = self.table.first() {
            self.max_score = best.score;
        }
    }

    /// IRSET::MergeEntries: collapses adjacent entries with the same MDT
    /// index (the table must be sorted by index), summing scores and, if
    /// `add_hits`, hit counts.
    pub fn merge_entries(&mut self, add_hits: bool) {
        if self.table.is_empty() {
            return;
        }
        let mut out: Vec<IResult> = Vec::with_capacity(self.table.len());
        out.push(self.table[0]);
        for x in &self.table[1..] {
            let cur = out.last_mut().unwrap();
            if cur.mdt == x.mdt {
                if add_hits {
                    cur.hits += x.hits;
                }
                let y = x.score;
                cur.score += y;
                if y > self.max_score {
                    self.max_score = y;
                }
                if y < self.min_score {
                    self.min_score = y;
                }
            } else {
                out.push(*x);
            }
        }
        for r in &out {
            if r.score < self.min_score {
                self.min_score = r.score;
            }
            if r.score > self.max_score {
                self.max_score = r.score;
            }
        }
        self.table = out;
    }

    /// IRSET::ComputeScores: hit count times inverse document frequency,
    /// normalized to unit length, times the term weight.
    pub fn compute_scores(&mut self, term_weight: i32, docs_in_db: usize) {
        if self.table.is_empty() {
            return;
        }
        let docs_in_rs = self.table.len() as f64;
        let inv_doc_freq = docs_in_db as f64 / docs_in_rs;
        let mut sum_sq = 0.0f64;
        for r in &mut self.table {
            let s = r.hits as f64 * inv_doc_freq;
            r.score = s;
            sum_sq += s * s;
        }
        let mut sqrt_sum = sum_sq.sqrt();
        if sqrt_sum == 0.0 {
            sqrt_sum = 1.0;
        }
        for r in &mut self.table {
            let s = r.score / sqrt_sum * term_weight as f64;
            if s > self.max_score {
                self.max_score = s;
            }
            if s < self.min_score {
                self.min_score = s;
            }
            r.score = s;
        }
    }

    /// IRSET::MultiplyScores, for scores that are computed already.
    pub fn multiply_scores(&mut self, factor: f64) {
        let mut lowest = 0.0f64;
        for r in &mut self.table {
            let s = r.score * factor;
            if s > self.max_score {
                self.max_score = s;
            }
            if s < lowest {
                lowest = s;
            }
            r.score = s;
        }
        if !self.table.is_empty() {
            self.min_score = lowest;
        }
    }

    /// IRSET::Or.
    pub fn or(&mut self, other: &IrSet) {
        self.table.extend_from_slice(&other.table);
        self.sort_by_index();
        self.merge_entries(false);
    }

    fn find(&self, mdt: u64) -> Option<usize> {
        self.table.binary_search_by(|r| mdt.cmp(&r.mdt)).ok()
    }

    /// IRSET::And (the bsearch version, used when MULTI is not defined):
    /// keeps the entries of `self` also in `other`, adding the other
    /// entry's hits and score.
    pub fn and(&mut self, other: &IrSet) {
        self.sort_by_index();
        let mut mine = IrSet::new();
        for o in &other.table {
            if let Some(i) = self.find(o.mdt) {
                let m = &mut self.table[i];
                m.hits += o.hits;
                let y = o.score;
                m.score += y;
                if y > self.max_score {
                    self.max_score = y;
                }
                if y < self.min_score {
                    self.min_score = y;
                }
                mine.push(*m);
            }
        }
        mine.sort_by_index();
        mine.merge_entries(false);
        if mine.max_score > self.max_score {
            self.max_score = mine.max_score;
        }
        if mine.min_score < self.min_score {
            self.min_score = mine.min_score;
        }
        self.table = mine.table;
    }

    /// IRSET::AndNot: replaces `self` with the entries of `other` that are
    /// not in `self`. INDEX::Search calls it as right.AndNot(left), so the
    /// result is left minus right. The score range of `self` is kept.
    pub fn and_not(&mut self, other: &IrSet) {
        self.sort_by_index();
        let mut mine = IrSet::new();
        for o in &other.table {
            if self.find(o.mdt).is_none() {
                mine.push(*o);
            }
        }
        mine.sort_by_index();
        mine.merge_entries(false);
        self.table = mine.table;
    }

    /// RSET::GetScaledScore with the range set from this set.
    pub fn scaled_score(&self, score: f64, scale: i32) -> i32 {
        let diff = self.max_score - self.min_score;
        if diff == 0.0 {
            return scale;
        }
        // Rounding made the best result 99.99999999999999, and so 99.
        (((score - self.min_score) * scale as f64) / diff + 1e-9) as i32
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn set(ids: &[(u64, i64)]) -> IrSet {
        let mut s = IrSet::new();
        for &(mdt, hits) in ids {
            s.push(IResult { mdt, hits, score: 0.0 });
        }
        s.sort_by_index();
        s.merge_entries(true);
        s
    }

    #[test]
    fn merge_adds_hits() {
        let s = set(&[(2, 1), (1, 1), (2, 1)]);
        assert_eq!(s.table.len(), 2);
        assert_eq!(s.table[0].hits, 2);
        assert_eq!(s.min_score, 0.0);
    }

    #[test]
    fn and_not_is_left_minus_right() {
        let left = set(&[(1, 1), (2, 1), (3, 1)]);
        let mut right = set(&[(2, 1)]);
        right.and_not(&left);
        let ids: Vec<u64> = right.table.iter().map(|r| r.mdt).collect();
        assert_eq!(ids, vec![3, 1]);
    }

    #[test]
    fn scores() {
        let mut s = set(&[(1, 1), (2, 3)]);
        s.compute_scores(1, 10);
        assert!(s.table[0].score > s.table[1].score);
        s.sort_by_score();
        assert_eq!(s.table[0].mdt, 2);
    }
}
