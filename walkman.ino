/*
 * Meowstronaut walkman
 */

#include <SPI.h>
#include <SD.h>
#include <vector>

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"

// ---------- pin config ----------

// pcm5102a
#define I2S_BCK 26
#define I2S_WS  25
#define I2S_DOUT 33

// sdcard
#define SD_CS   15
#define SD_SCK  14
#define SD_MOSI 13
#define SD_MISO 12

// buttons
#define PIN_NXT    16
#define PIN_PRV    19
#define PIN_VOLUP  2
#define PIN_VOLDN  4
#define PIN_PSPL   27

SPIClass hspi(HSPI);

// ---------- audio objects ----------

I2SStream i2sOut;                 // raw I2S output
VolumeStream volumeOut(i2sOut);   // volume-controlled output, everything writes here
EncodedAudioStream *mp3Decoder = nullptr;  // built per-track (needs fresh decoder state each file)

uint8_t buffer[4096];

float currentVolume = 0.6f;       // 0.0 - 1.0

// ---------- playlist ----------

std::vector<String> playlist;     // filenames, e.g. "/song.mp3", in SD scan order
size_t playPointer = 0;

// pendingSkip: 0 = none, 1 = next was pressed, -1 = prev was pressed.
// Consumed once per track by playNext() to decide how to move the pointer.
volatile int pendingSkip = 0;

// pause state, toggled by pspl
volatile bool paused = false;

// ---------- WAV header ----------

struct MyWavHeader {
  char riff[4];
  uint32_t overall_size;
  char wave[4];

  char fmt_chunk_marker[4];
  uint32_t length_of_fmt;
  uint16_t format_type;
  uint16_t channels;
  uint32_t sample_rate;
  uint32_t byterate;
  uint16_t block_align;
  uint16_t bits_per_sample;

  char data_chunk_header[4];
  uint32_t data_size;
};

// ---------- buttons / debounce ----------

struct Button {
  int pin;
  bool lastRaw;
  bool stable;
  unsigned long lastChangeMs;
};

const unsigned long DEBOUNCE_MS = 40;

Button btnNext{PIN_NXT, HIGH, HIGH, 0};
Button btnPrev{PIN_PRV, HIGH, HIGH, 0};
Button btnVolUp{PIN_VOLUP, HIGH, HIGH, 0};
Button btnVolDn{PIN_VOLDN, HIGH, HIGH, 0};
Button btnPausePlay{PIN_PSPL, HIGH, HIGH, 0};

// returns true exactly once, on the debounced transition to pressed (LOW)
bool pressedEdge(Button &b) {
  bool raw = digitalRead(b.pin);

  if (raw != b.lastRaw) {
    b.lastChangeMs = millis();
    b.lastRaw = raw;
  }

  if ((millis() - b.lastChangeMs) > DEBOUNCE_MS && b.stable != raw) {
    b.stable = raw;
    if (b.stable == LOW) {
      return true;
    }
  }
  return false;
}

void applyVolume() {
  volumeOut.setVolume(currentVolume);
  Serial.printf("Volume: %.2f\n", currentVolume);
}

// Poll all buttons. Call this frequently (every audio chunk) so controls
// stay responsive mid-track, not just between songs.
void checkButtons() {
  if (pressedEdge(btnVolUp)) {
    currentVolume = min(1.0f, currentVolume + 0.05f);
    applyVolume();
  }
  if (pressedEdge(btnVolDn)) {
    currentVolume = max(0.0f, currentVolume - 0.05f);
    applyVolume();
  }
  if (pressedEdge(btnPausePlay)) {
    paused = !paused;
    Serial.println(paused ? "Paused" : "Resumed");
  }
  if (pressedEdge(btnNext)) {
    pendingSkip = 1;
    Serial.println("Next requested");
  }
  if (pressedEdge(btnPrev)) {
    pendingSkip = -1;
    Serial.println("Prev requested");
  }
}

// Blocks while paused, still servicing buttons so pspl/nxt/prv work
// even while the track is on hold. Returns true if a skip was requested
// while paused (caller should bail out of playback).
bool waitWhilePaused() {
  while (paused) {
    checkButtons();
    if (pendingSkip != 0) return true;
    delay(20);
  }
  return false;
}

// ---------- helpers ----------

bool hasExtension(const String &name, const char *ext) {
  String lower = name;
  lower.toLowerCase();
  String e = ext;
  e.toLowerCase();
  return lower.endsWith(e);
}

void buildPlaylist() {
  playlist.clear();

  File root = SD.open("/");
  File file = root.openNextFile();

  while (file) {
    if (!file.isDirectory()) {
      String name = file.name();
      if (hasExtension(name, ".wav") || hasExtension(name, ".mp3")) {
        if (!name.startsWith("/")) name = "/" + name;
        playlist.push_back(name);
      }
    }
    file = root.openNextFile();
  }
  root.close();

  Serial.println();
  Serial.println("Playlist:");
  for (size_t i = 0; i < playlist.size(); i++) {
    Serial.printf("  [%u] %s\n", (unsigned)i, playlist[i].c_str());
  }
}

// ---------- WAV playback ----------

void playWav(const String &filename) {
  File wavFile = SD.open(filename.c_str());
  if (!wavFile) {
    Serial.printf("Cannot open WAV: %s\n", filename.c_str());
    return;
  }

  MyWavHeader header;
  wavFile.read((uint8_t *)&header, sizeof(header));

  Serial.println("===== WAV INFO =====");
  Serial.printf("File: %s\n", filename.c_str());
  Serial.printf("Channels: %d\n", header.channels);
  Serial.printf("Sample Rate: %lu\n", header.sample_rate);
  Serial.printf("Bits: %d\n", header.bits_per_sample);
  Serial.printf("Data Size: %lu\n", header.data_size);

  auto config = i2sOut.defaultConfig(TX_MODE);
  config.sample_rate = header.sample_rate;
  config.channels = header.channels;
  config.bits_per_sample = header.bits_per_sample;
  config.pin_bck = I2S_BCK;
  config.pin_ws = I2S_WS;
  config.pin_data = I2S_DOUT;
  i2sOut.begin(config);

  auto volConfig = volumeOut.defaultConfig();
  volConfig.copyFrom(config);
  volumeOut.begin(volConfig);
  applyVolume();

  size_t bytesRead;
  while ((bytesRead = wavFile.read(buffer, sizeof(buffer))) > 0) {
    checkButtons();

    if (waitWhilePaused()) break;
    if (pendingSkip != 0) break;

    volumeOut.write(buffer, bytesRead);
  }

  wavFile.close();
  volumeOut.end();
  i2sOut.end();

  Serial.println("WAV playback finished");
}

// ---------- MP3 playback ----------

void playMp3(const String &filename) {
  File mp3File = SD.open(filename.c_str());
  if (!mp3File) {
    Serial.printf("Cannot open MP3: %s\n", filename.c_str());
    return;
  }

  Serial.println("===== MP3 =====");
  Serial.printf("File: %s\n", filename.c_str());

  auto config = i2sOut.defaultConfig(TX_MODE);
  config.sample_rate = 44100;
  config.channels = 2;
  config.bits_per_sample = 16;
  config.pin_bck = I2S_BCK;
  config.pin_ws = I2S_WS;
  config.pin_data = I2S_DOUT;
  i2sOut.begin(config);

  auto volConfig = volumeOut.defaultConfig();
  volConfig.copyFrom(config);
  volumeOut.begin(volConfig);
  applyVolume();

  // fresh decoder per track, writes into volumeOut (which writes into i2sOut)
  mp3Decoder = new EncodedAudioStream(&volumeOut, new MP3DecoderHelix());
  mp3Decoder->begin();

  StreamCopy copier(*mp3Decoder, mp3File);

  while (mp3File.available()) {
    checkButtons();
/*
 * Meowstronaut walkman
 */

#include <SPI.h>
#include <SD.h>
#include <vector>

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
…}



    if (waitWhilePaused()) break;
    if (pendingSkip != 0) break;

    if (!copier.copy()) break;
  }

  mp3Decoder->end();
  delete mp3Decoder;
  mp3Decoder = nullptr;

  mp3File.close();
  volumeOut.end();
  i2sOut.end();

  Serial.println("MP3 playback finished");
}

// ---------- dispatch ----------

void playFile(const String &filename) {
  if (hasExtension(filename, ".wav")) {
    playWav(filename);
  } else if (hasExtension(filename, ".mp3")) {
    playMp3(filename);
  } else {
    Serial.printf("Unknown file type, skipping: %s\n", filename.c_str());
  }
}

void playNext() {
  if (playlist.empty()) return;

  Serial.printf("Now playing [%u]: %s\n", (unsigned)playPointer, playlist[playPointer].c_str());
  playFile(playlist[playPointer]);

  if (pendingSkip == 1) {
    playPointer = (playPointer + 1) % playlist.size();
  } else if (pendingSkip == -1) {
    playPointer = (playPointer - 1 + playlist.size()) % playlist.size();
  } else {
    // finished naturally -> just move on to the next track
    playPointer = (playPointer + 1) % playlist.size();
  }
  pendingSkip = 0;
}

// ---------- setup / loop ----------

void setupButtons() {
  pinMode(PIN_VOLUP, INPUT_PULLUP);
  pinMode(PIN_VOLDN, INPUT_PULLUP);
  pinMode(PIN_PSPL, INPUT_PULLUP);

  // GPIO 34/35 have no internal pulls - need external pullups on the board
  pinMode(PIN_NXT, INPUT);
  pinMode(PIN_PRV, INPUT_PULLUP);
}

void setup() {
  Serial.begin(115200);
  delay(100);

  Serial.println();
  Serial.println("=========================");
  Serial.println("Meowstronaut Walkman");
  Serial.println("=========================");

  setupButtons();

  Serial.println("Initializing HSPI...");
  hspi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

  Serial.println("Initializing SD card...");
  if (!SD.begin(SD_CS, hspi)) {
    Serial.println("SD card initialization FAILED!");
    return;
  }
  Serial.println("SD card initialized successfully!");

  buildPlaylist();

  if (playlist.empty()) {
    Serial.println("No playable files found on SD card.");
    return;
  }

  // playlist order stays as scanned - only the starting point is random
  randomSeed(esp_random());
  playPointer = random(0, playlist.size());
  Serial.printf("Starting at pointer %u -> %s\n", (unsigned)playPointer, playlist[playPointer].c_str());

  // AudioTools logging (optional, comment out if too noisy)
  // AudioLogger::instance().begin(Serial, AudioLogger::Warning);
}

void loop() {
  playNext();
  delay(100); // small gap between tracks
}


