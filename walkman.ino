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

//buttons
#define nxt 34
#define prv 35
#define vulpus 2
#define vulneg 4
#define pspl

SPIClass hspi(HSPI);

// ---------- audio objects ----------

I2SStream i2sOut;                 // shared I2S output
EncodedAudioStream *mp3Decoder = nullptr;  // built per-track (needs fresh decoder state each file)

uint8_t buffer[4096];

// ---------- playlist ----------

std::vector<String> playlist;     // filenames, e.g. "/song.mp3"
std::vector<int> playOrder;       // shuffled indices into playlist
size_t playPointer = 0;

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
        // ensure it starts with "/"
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

void shufflePlaylist() {
  playOrder.clear();
  for (size_t i = 0; i < playlist.size(); i++) playOrder.push_back(i);

  // Fisher-Yates shuffle
  randomSeed(esp_random());
  for (int i = playOrder.size() - 1; i > 0; i--) {
    int j = random(0, i + 1);
    int tmp = playOrder[i];
    playOrder[i] = playOrder[j];
    playOrder[j] = tmp;
  }

  playPointer = 0;

  Serial.println();
  Serial.println("Shuffled order:");
  for (size_t i = 0; i < playOrder.size(); i++) {
    Serial.printf("  %u -> %s\n", (unsigned)i, playlist[playOrder[i]].c_str());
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

  // reconfigure I2S output for this file's format
  auto config = i2sOut.defaultConfig(TX_MODE);
  config.sample_rate = header.sample_rate;
  config.channels = header.channels;
  config.bits_per_sample = header.bits_per_sample;
  config.pin_bck = I2S_BCK;
  config.pin_ws = I2S_WS;
  config.pin_data = I2S_DOUT;
  i2sOut.begin(config);

  size_t bytesRead;
  while ((bytesRead = wavFile.read(buffer, sizeof(buffer))) > 0) {
    i2sOut.write(buffer, bytesRead);
  }

  wavFile.close();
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

  // I2S output: start with a sane default, the decoder will update
  // sample rate / channels automatically once it reads the first frame.
  auto config = i2sOut.defaultConfig(TX_MODE);
  config.sample_rate = 44100;
  config.channels = 2;
  config.bits_per_sample = 16;
  config.pin_bck = I2S_BCK;
  config.pin_ws = I2S_WS;
  config.pin_data = I2S_DOUT;
  i2sOut.begin(config);

  // fresh decoder per track
  mp3Decoder = new EncodedAudioStream(&i2sOut, new MP3DecoderHelix());
  mp3Decoder->begin();

  StreamCopy copier(*mp3Decoder, mp3File);

  while (mp3File.available()) {
    if (!copier.copy()) break;
  }

  mp3Decoder->end();
  delete mp3Decoder;
  mp3Decoder = nullptr;

  mp3File.close();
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
  if (playOrder.empty()) return;

  if (playPointer >= playOrder.size()) {
    // reshuffle and start over once we've played everything
    shufflePlaylist();
  }

  int idx = playOrder[playPointer];
  playPointer++;

  playFile(playlist[idx]);
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=========================");
  Serial.println("Meowstronaut Walkman");
  Serial.println("=========================");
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

  shufflePlaylist();

  // AudioTools logging (optional, comment out if too noisy)
  // AudioLogger::instance().begin(Serial, AudioLogger::Warning);
}

void loop() {
  if 
  playNext();
  // small gap between tracks
  delay(250);
}

