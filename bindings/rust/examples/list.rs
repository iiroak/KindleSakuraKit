// SPDX-License-Identifier: GPL-3.0-only
//! A small reading queue drawn entirely with rectangles.
use sakurakit::{Mode, Surface};
use std::{
    env,
    fs::File,
    io::{self, Write},
};

fn main() -> io::Result<()> {
    let path = env::args_os().nth(1).ok_or_else(|| {
        io::Error::new(io::ErrorKind::InvalidInput, "Expected a .pgm output path")
    })?;
    let (width, height) = (600, 800);
    let mut screen = Surface::new(width, height, 6)?;
    screen.fill(28, 36, 178, 20, 0)?;
    screen.fill(28, 78, 544, 3, 0)?;
    for (i, progress) in [90, 76, 60, 32, 10].into_iter().enumerate() {
        let y = 112 + i as i32 * 132;
        screen.fill(28, y, 72, 96, 24 + i as u8 * 32)?;
        screen.fill(35, y, 2, 96, 255)?;
        screen.fill(126, y + 9, 210 + (i as u32 * 79 % 167), 14, 0)?;
        screen.fill(126, y + 40, 124, 9, 110)?;
        screen.fill(126, y + 77, 440, 8, 216)?;
        screen.fill(126, y + 77, 440 * progress / 100, 8, 0)?;
    }
    screen.present(Mode::Ui, |frame| {
        let mut file = File::create(&path)?;
        write!(file, "P5\n{width} {height}\n255\n")?;
        file.write_all(frame.pixels)
    })?;
    Ok(())
}
