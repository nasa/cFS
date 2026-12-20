// (D11.8a) bbdump prints a saved Black Box file for a person to read. Build it
// from the rust/ folder with
//   cargo build --release -p bbdump
// and run target/release/bbdump <file>, or add --report for the same
// incident report the spacecraft would write. "mod parse;" pulls in parse.rs.
mod parse;

use analyzer_logic::analysis::{self, name_of, Rules};
use analyzer_logic::report::{self, Sink};
use analyzer_logic::text::LineBuf;
use analyzer_logic::timeline;
use std::io::Write;
use std::process::ExitCode;

// (D11.8c) println! panics when it cannot write, and that happens every time
// the output goes into a pipe that is closed early, as in "bbdump f | head".
// A reader who has seen enough is not an error, so say() hands the failure
// back instead, and the callers simply stop writing.
fn say(line: &str) -> bool {
    writeln!(std::io::stdout().lock(), "{line}").is_ok()
}

// (D11.8) The same trait that sends lines to a file on the spacecraft sends
// them to the terminal here. report::write has no idea which one it got.
struct StdoutSink;

impl Sink for StdoutSink {
    fn line(&mut self, text: &mut LineBuf<128>) {
        let _ = say(&String::from_utf8_lossy(text.as_bytes()));
    }
}

fn print_records(parsed: &parse::Parsed) {
    for rec in &parsed.records {
        // (D11.8b) Both strings come from the file, and the file may have been
        // tampered with or damaged. A raw escape character inside an app name
        // could change colours, move the cursor or rewrite earlier lines of
        // a terminal. Both go through LineBuf, which replaces everything
        // that is not plain printable text.
        let mut text = LineBuf::<128>::new();
        text.push_untrusted(name_of(&rec.text));
        let mut app = LineBuf::<32>::new();
        app.push_untrusted(name_of(&rec.app));
        let line = format!(
            "{}#{:<6} t={:<10} {:<10} {:>4} {:<8} {}",
            if rec.sequence == parsed.trigger_sequence {
                '>'
            } else {
                ' '
            },
            rec.sequence,
            rec.seconds,
            String::from_utf8_lossy(app.as_bytes()),
            rec.event_id,
            timeline::type_name(rec.event_type),
            String::from_utf8_lossy(text.as_bytes()),
        );
        if !say(&line) {
            return;
        }
    }
}

// (D11.9) The same default rules as the table the spacecraft starts with.
fn default_rules() -> Rules {
    Rules {
        min_type: 3,
        burst_count: 5,
        burst_seconds: 10,
        repeat_count: 4,
        ignore_app: [0; 20],
    }
}

fn run(path: &str, with_report: bool) -> Result<(), String> {
    let bytes = parse::read_limited(path)?;
    let parsed = parse::parse(&bytes).map_err(|e| format!("{path}: {e}"))?;

    let _ = say(&format!(
        "{}: {} records, trigger #{}",
        path,
        parsed.records.len(),
        parsed.trigger_sequence
    ));
    if !with_report {
        print_records(&parsed);
        return Ok(());
    }

    let rules = default_rules();
    let findings = analysis::analyze(&parsed.records, &rules);
    match findings.trigger {
        Some(trigger) => {
            let win = timeline::window(
                parsed.records.len(),
                trigger,
                timeline::BEFORE,
                timeline::AFTER,
            );
            report::write(&mut StdoutSink, &parsed.records, &findings, &win);
        }
        None => {
            let _ = say("No trouble found.");
        }
    }
    Ok(())
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let with_report = args.iter().any(|a| a == "--report");
    let files: Vec<&String> = args.iter().filter(|a| *a != "--report").collect();

    if files.len() != 1 {
        eprintln!("usage: bbdump [--report] <file>");
        return ExitCode::from(2);
    }
    match run(files[0], with_report) {
        Ok(()) => ExitCode::SUCCESS,
        Err(why) => {
            eprintln!("bbdump: {why}");
            ExitCode::FAILURE
        }
    }
}
