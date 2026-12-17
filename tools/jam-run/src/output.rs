//! What the program shows and plays: counted always, written to a video file on request.

use anyhow::{bail, Context, Result};
use std::fs::File;
use std::io::{BufWriter, Write};
use std::path::PathBuf;
use std::process::{Child, Command, Stdio};

const PALETTE: usize = 256 * 3;
// What a recording can take of this machine, whatever the program says
const MAX_PIXELS: usize = 1920 * 1200;
const MAX_RATE: u32 = 240;
const MAX_SECONDS: u64 = 3600;
const MAX_SOUND: u64 = 2 << 30;

#[derive(Default)]
pub struct Output {
    dir: Option<PathBuf>,
    pub video: Option<Video>,
    pub audio: Option<Audio>,
    encoder: Option<Child>,
    recording: Option<(usize, usize, u32)>,
    encoded_frames: u64,
    audio_start: f64,
    samples: Option<BufWriter<File>>,
}

pub struct Video {
    pub width: usize,
    pub height: usize,
    pub refresh_rate: u32,
    pub raw: bool,
    pub frames: u64,
    previous_seconds: f64,
    previous_frames: u64,
}

pub struct Audio {
    pub channels: u16,
    pub sample_rate: u32,
    pub sample_size: usize,
    pub bytes: u64,
}

impl Video {
    pub fn seconds(&self) -> f64 {
        self.previous_seconds + (self.frames - self.previous_frames) as f64 / f64::from(self.refresh_rate)
    }
}

impl Audio {
    pub fn seconds(&self) -> f64 {
        self.bytes as f64 / (f64::from(self.sample_rate) * f64::from(self.channels) * self.sample_size as f64)
    }
}

impl Output {
    pub fn new(dir: Option<PathBuf>) -> Self {
        // A whole path, so that ffmpeg never takes it for an option or for an address
        let dir = dir.map(|dir| std::path::absolute(&dir).unwrap_or(dir));
        Self { dir, ..Default::default() }
    }

    pub fn video_mode(&mut self, width: usize, height: usize, refresh_rate: u32, options: u64) -> Result<()> {
        if !(1..=4096).contains(&width) || !(1..=4096).contains(&height) || !(1..=1000).contains(&refresh_rate) {
            bail!("invalid video mode {width}x{height} at {refresh_rate} fps");
        }
        let frames = self.video.as_ref().map_or(0, |v| v.frames);
        let previous_seconds = self.video.as_ref().map_or(0.0, Video::seconds);
        if let Some(dir) = self.dir.as_ref().filter(|_| self.encoder.is_none()) {
            if width * height > MAX_PIXELS || refresh_rate > MAX_RATE {
                bail!("--out cannot record {width}x{height} at {refresh_rate} fps: the limits are {MAX_PIXELS} pixels and {MAX_RATE} fps");
            }
            let scale = if width <= 640 && height <= 480 { 3 } else { 1 };
            self.recording = Some((width, height, refresh_rate));
            let encoder = Command::new("ffmpeg")
                .args(["-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24"])
                .args(["-s", &format!("{width}x{height}"), "-r", &refresh_rate.to_string(), "-i", "-"])
                .args(["-vf", &format!("scale=iw*{scale}:ih*{scale}:flags=neighbor,pad=ceil(iw/2)*2:ceil(ih/2)*2")])
                .args(["-pix_fmt", "yuv420p", "-crf", "16"])
                .arg(dir.join("picture.mp4"))
                .stdin(Stdio::piped())
                .spawn()
                .context("--out needs ffmpeg")?;
            self.encoder = Some(encoder);
        }
        self.video = Some(Video { width, height, refresh_rate, raw: options & (1 << 5) != 0, frames, previous_seconds, previous_frames: frames });
        Ok(())
    }

    pub fn video_frame(&mut self, frame: &[u8]) -> Result<()> {
        let Some(video) = &mut self.video else { bail!("the program sent a frame before setting the video mode") };
        let expected = PALETTE + video.width * video.height;
        if frame.len() != expected {
            bail!("a {}x{} frame takes {expected} bytes, not {}", video.width, video.height, frame.len());
        }
        video.frames += 1;
        if let Some(encoder) = &mut self.encoder {
            let (palette, pixels) = frame.split_at(PALETTE);
            // Keep the encoder's original dimensions and timeline across guest mode changes.
            let (width, height, rate) = self.recording.expect("encoder mode");
            let target = (video.seconds() * f64::from(rate)).round() as u64;
            if target > MAX_SECONDS * u64::from(rate) {
                bail!("--out records up to an hour: use --seconds");
            }
            let mut rgb = Vec::with_capacity(width * height * 3);
            for y in 0..height {
                let row = y * video.height / height * video.width;
                for x in 0..width {
                    let color = pixels[row + x * video.width / width] as usize * 3;
                    rgb.extend_from_slice(&palette[color..color + 3]);
                }
            }
            while self.encoded_frames < target {
                encoder.stdin.as_mut().expect("piped").write_all(&rgb).context("ffmpeg stopped")?;
                self.encoded_frames += 1;
            }
        }
        Ok(())
    }

    pub fn audio_mode(&mut self, channels: u16, sample_rate: u32, format: u64) -> Result<()> {
        if !(4000..=192_000).contains(&sample_rate) || !(1..=8).contains(&channels) {
            bail!("invalid audio mode: {sample_rate} Hz, {channels} channel(s)");
        }
        let sample_size = match format {
            1 => 2,
            2 => 4,
            _ => bail!("unknown audio sample format {format}"),
        };
        if let Some(dir) = &self.dir {
            if let Some(old) = &self.audio {
                if (old.channels, old.sample_rate, old.sample_size) == (channels, sample_rate, sample_size) { return Ok(()); }
                if old.bytes != 0 { bail!("cannot change the audio format during recording"); }
            }
            self.audio_start = self.video.as_ref().map_or(0.0, Video::seconds);
            self.samples = Some(BufWriter::new(File::create(dir.join("sound.raw"))?));
        }
        self.audio = Some(Audio { channels, sample_rate, sample_size, bytes: 0 });
        Ok(())
    }

    pub fn audio_samples(&mut self, data: &[u8]) -> Result<()> {
        if let Some(audio) = &mut self.audio {
            audio.bytes += data.len() as u64;
        }
        if let Some(samples) = &mut self.samples {
            if self.audio.as_ref().is_some_and(|audio| audio.bytes > MAX_SOUND) {
                bail!("--out records up to 2 GB of sound: use --seconds");
            }
            samples.write_all(data)?;
        }
        Ok(())
    }

    /// Joins picture and sound into video.mp4.
    pub fn finish(&mut self) -> Result<Option<PathBuf>> {
        let (Some(dir), Some(mut encoder)) = (self.dir.clone(), self.encoder.take()) else { return Ok(None) };
        drop(encoder.stdin.take());
        if !encoder.wait()?.success() || self.encoded_frames == 0 {
            bail!("ffmpeg did not produce a video");
        }
        let (picture, sound, video) = (dir.join("picture.mp4"), dir.join("sound.raw"), dir.join("video.mp4"));
        match (&self.audio, self.samples.take()) {
            (Some(audio), Some(mut samples)) if audio.bytes > 0 => {
                samples.flush()?;
                let status = Command::new("ffmpeg")
                    .args(["-y", "-loglevel", "error", "-i"])
                    .arg(&picture)
                    .args(["-f", if audio.sample_size == 2 { "s16le" } else { "s32le" }])
                    .args(["-ar", &audio.sample_rate.to_string(), "-ac", &audio.channels.to_string(), "-i"])
                    .arg(&sound)
                    .args(["-af", &format!("adelay={}:all=1", (self.audio_start * 1000.0).round() as u64)])
                    .args(["-c:v", "copy", "-c:a", "aac", "-b:a", "128k"])
                    .arg(&video)
                    .status()?;
                if !status.success() {
                    bail!("ffmpeg could not join picture and sound");
                }
                std::fs::remove_file(&picture)?;
                std::fs::remove_file(&sound)?;
            }
            _ => std::fs::rename(&picture, &video)?,
        }
        Ok(Some(video))
    }
}
