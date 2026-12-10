//! Audio + vibration over one native USB Serial/JTAG connection.
//!
//! SBP1 (unchanged): magic[4] + seq:u32 + rate:u32 + count:u16
//!      + flags:u16 + fnv1a32(payload):u32 = 20-byte header
//!      payload: 512 little-endian i32 left-channel PCM samples.
//!
//! SBV1 (new): magic[4] + audio_seq:u32 + count:u16
//!      + flags:u16 + fnv1a32(payload):u32 = 16-byte header
//!      payload: `count` repetitions of (timestamp_us:u64, adc_raw:u16).
//! All fields are little-endian. `audio_seq` associates the ADC burst with
//! the audio packet most recently transferred; not sample-accurate sync.

use esp_hal::{usb::usb_serial_jtag::UsbSerialJtag, Blocking};

use crate::{
    sensors::microphone::{SAMPLE_RATE, SAMPLES_PER_BLOCK},
    sensors::vibration::{VibrationBurst, SAMPLES_PER_BURST},
};

pub struct UsbPcmLogger<'d> {
    usb: UsbSerialJtag<'d, Blocking>,
    sequence: u32,
}

impl<'d> UsbPcmLogger<'d> {
    pub fn new(usb: UsbSerialJtag<'d, Blocking>) -> Self {
        Self { usb, sequence: 0 }
    }

    /// The host sends ASCII 'S' after opening the NATIVE USB Serial/JTAG port.
    pub fn wait_for_start(&mut self) {
        loop {
            match self.usb.read_byte() {
                Ok(b'S') => break,
                Ok(_) => {},
                // `WouldBlock` means no data yet, not a fatal error.
                Err(_) => core::hint::spin_loop(),
            }
        }
    }

    /// Poll the start command without blocking, so the main loop can also
    /// update the temperature display while waiting for the PC.
    pub fn start_requested(&mut self) -> bool {
        matches!(self.usb.read_byte(), Ok(b'S'))
    }

    /// Send one 512-sample audio block and return its sequence number.
    pub fn send_block(&mut self, pcm32_le: &[u8], dma_near_full: bool) -> u32 {
        assert_eq!(pcm32_le.len(), SAMPLES_PER_BLOCK * 4);
        let seq = self.sequence;
        
        let mut header = [0u8; 20];
        header[0..4].copy_from_slice(b"SBP1");
        header[4..8].copy_from_slice(&seq.to_le_bytes());
        header[8..12].copy_from_slice(&SAMPLE_RATE.to_le_bytes());
        header[12..14].copy_from_slice(&(SAMPLES_PER_BLOCK as u16).to_le_bytes());
        let flags: u16 = if dma_near_full { 1 } else { 0 };
        header[14..16].copy_from_slice(&flags.to_le_bytes());
        header[16..20].copy_from_slice(&fnv1a32(pcm32_le).to_le_bytes());

        self.usb.write(&header).unwrap();
        self.usb.write(pcm32_le).unwrap();
        self.sequence = self.sequence.wrapping_add(1);
        seq
    }

    /// Send timestamped ADC samples acquired AFTER audio_seq was delivered.
    pub fn send_vibration(&mut self, audio_seq: u32, burst: &VibrationBurst) {
        const ENTRY_BYTES: usize = 10; // u64 timestamp_us + u16 raw ADC
        let mut payload = [0u8; SAMPLES_PER_BURST * ENTRY_BYTES];

        for (i, sample) in burst.samples.iter().enumerate() {
            let start = i * ENTRY_BYTES;
            payload[start..start + 8].copy_from_slice(&sample.timestamp_us.to_le_bytes());
            payload[start + 8..start + 10].copy_from_slice(&sample.adc_raw.to_le_bytes());
        }

        let mut header = [0u8; 16];
        header[0..4].copy_from_slice(b"SBV1");
        header[4..8].copy_from_slice(&audio_seq.to_le_bytes());
        header[8..10].copy_from_slice(&(SAMPLES_PER_BURST as u16).to_le_bytes());
        header[10..12].copy_from_slice(&0u16.to_le_bytes()); // reserved flags
        header[12..16].copy_from_slice(&fnv1a32(&payload).to_le_bytes());

        self.usb.write(&header).unwrap();
        self.usb.write(&payload).unwrap();
    }

    /// Flush any final short USB packet once the recording has ended.
    pub fn finish(&mut self) {
        self.usb.flush_tx().unwrap();
    }
}

fn fnv1a32(data: &[u8]) -> u32 {
    let mut hash = 0x811C9DC5u32;
    for &byte in data {
        hash ^= byte as u32;
        hash = hash.wrapping_mul(0x01000193);
    }
    hash
}