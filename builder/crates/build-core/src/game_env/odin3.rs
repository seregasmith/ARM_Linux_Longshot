//! Odin 3 launch defaults. The game reads these before Vulkan device selection.
//! Keep explicit overrides, including an empty value in the process environment.
use super::{Env, OsString, Path};

const DEFAULTS: &[(&str, &str)] = &[
    ("RX_VK_ASYNC", "1"),
    ("RX_VK_RECORDER", "thread"),
    ("RX_VK_SYNC_PIPELINES", "1"),
    ("RX_VK_PRECOMPILE", "0"),
    ("RX_VK_CAP_SPARE_MB", "64"),
    ("RX_VK_CAP_READY", "0"),
    ("RX_VK_CAP_ARENA_MB", "0"),
    ("RX_VK_TARGET_POOL_MB", "32"),
    ("RX_VK_VRAM_MB", "1536"),
    ("RX_VK_TURNIP_VERTEX_SHORT", "1"),
    // OccSampleTest applies this only to new queries in child Castle Market.
    ("RX_VK_OCC_MIN_SAMPLES", "64"),
    ("MALLOC_ARENA_MAX", "2"),
    ("MALLOC_MMAP_THRESHOLD_", "131072"),
    ("MALLOC_TRIM_THRESHOLD_", "131072"),
];

// Optional local pipeline data. Never take environment names or arbitrary values from this file.
fn hints(text: &str) -> Option<[&str; 3]> {
    fn keys(s: &str, count: usize) -> bool {
        s.split(',').count() == count && s.split(',').all(|k| k.len() == 16 && k.bytes().all(|b| b.is_ascii_hexdigit()))
    }
    let mut lines = text.lines();
    let (schedule, defer, warm) = (lines.next()?, lines.next()?, lines.next()?);
    let (programs, pipelines) = schedule.strip_prefix("address-short:")?.split_once(':')?;
    if lines.next().is_some() || !keys(programs, 5) || !keys(pipelines, 9) || !keys(defer, 22) {
        return None;
    }
    if warm.split(',').count() != 3 || !warm.split(',').all(|entry| keys(&entry.replace(':', ","), 3)) {
        return None;
    }
    Some([schedule, defer, warm])
}

pub(super) fn defaults(env: &mut Env, get: &dyn Fn(&str) -> Option<OsString>, game: &Path, ids: &[u8]) {
    if !ids.split(|&b| b == 0).any(|id| id == b"ayn,odin3") {
        return;
    }
    for &(key, value) in DEFAULTS {
        if env.get(key).is_none() && get(key).is_none() {
            env.put(key, value);
        }
    }
    env.notes.push("env: Odin 3 launch defaults".into());
    let names = ["RX_VK_TURNIP_VERTEX_LIFETIME", "RX_VK_TURNIP_SHORT_DEFER", "RX_VK_TURNIP_SHORT_WARM"];
    if names.iter().any(|key| env.get(key).is_some() || get(key).is_some()) {
        return;
    }
    let path = game.join("config/odin3-pipelines.txt");
    if path.symlink_metadata().is_ok_and(|m| m.is_file() && m.len() <= 1024)
        && let Ok(text) = std::fs::read_to_string(path)
        && let Some(values) = hints(&text)
    {
        for (key, value) in names.into_iter().zip(values) {
            env.put(key, value);
        }
        env.notes.push("env: Odin 3 local pipeline hints".into());
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::game_env::{resolve_text, switches};

    #[test]
    fn empty_file_and_overrides() {
        let get = |_: &str| None;
        let mut env = resolve_text(&get, Some(("", false)), None);
        let path = Path::new("unused");
        defaults(&mut env, &get, path, b"ayn,odin3pro\0qcom,other\0");
        assert!(env.set.is_empty());
        defaults(&mut env, &get, path, b"ayn,odin3\0qcom,other\0");
        for &(name, value) in DEFAULTS {
            assert_eq!(env.get(name), Some(value));
            if name.starts_with("RX_") {
                assert!(switches::stranger(name).is_none());
            }
        }
        assert_eq!(env.get("RX_VK_OCC_MIN_SAMPLES"), Some("64"));
        assert_eq!(env.get("LONGSHOT_SET"), None);
        let mut custom = resolve_text(&get, Some(("RX_VK_ASYNC=0\nRX_VK_OCC_MIN_SAMPLES=0", false)), None);
        defaults(&mut custom, &|k| (k == "RX_VK_VRAM_MB").then(OsString::new), path, b"ayn,odin3");
        assert_eq!(custom.get("RX_VK_ASYNC"), Some("0"));
        assert_eq!(custom.get("RX_VK_OCC_MIN_SAMPLES"), Some("0"));
        assert_eq!(custom.get("RX_VK_VRAM_MB"), None);
    }

    #[test]
    fn only_complete_pipeline_lists_are_accepted() {
        let list = |n| vec!["0123456789abcdef"; n].join(",");
        let warm = list(3).replace(',', ":");
        let text = format!("address-short:{}:{}\n{}\n{warm},{warm},{warm}\n", list(5), list(9), list(22));
        assert!(hints(&text).is_some());
        assert!(hints(&text.replace('a', "/")).is_none());
        assert!(hints(&format!("{text}RX_VK_ASYNC=0")).is_none());
        assert!(hints("").is_none());
    }
}
