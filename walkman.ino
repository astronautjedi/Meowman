/*
 * Meowstronaut walkman
 */


#include <SPI.h>
#include <SD.h>

File myFile;
const int CS = 5;

void WriteFile(const char * path, const char * message){
  // open the file. note that only one file can be open at a time,
  // so you have to close this one before opening another.
  myFile = SD.open(path, FILE_WRITE);
  // if the file opened okay, write to it:
  if (myFile) {
    Serial.printf("Writing to %s ", path);
    myFile.println(message);
    myFile.close(); // close the file:
    Serial.println("completed.");
  } 
  // if the file didn't open, print an error:
  else {
    Serial.println("error opening file ");
    Serial.println(path);
  }
}


void ReadFile(const char * path){
  // open the file for reading:
  myFile = SD.open(path);
  if (myFile) {
     Serial.printf("Reading file from %s\n", path);
     // read from the file until there's nothing else in it:
    while (myFile.available()) {
      Serial.write(myFile.read());
    }
    myFile.close(); // close the file:
  } 
  else {
    // if the file didn't open, print an error:
    Serial.println("error opening test.txt");
  }
}

void setup() {
  Serial.begin(9600);    // Set serial baud rate to 9600
  delay(500);
  while (!Serial) { ; }  // wait for serial port to connect. Needed for native USB port only
  Serial.println("Initializing SD card...");
  if (!SD.begin(CS)) {
    Serial.println("initialization failed!");
    return;
  }
  Serial.println("initialization done.");

  WriteFile("/test.txt", "ElectronicWings.com");
  ReadFile("/test.txt");
}

void loop() {
  // nothing happens after setup
}




// PCM5102 Basic I2S Tone Generation on ESP32
// Arduino IDE: Install ESP32 board support from Espressif
// Library: No external library needed — using built-in ESP-IDF I2S

#include <driver/i2s.h>

// I2S pin configuration (match your wiring)
#define I2S_BCK_PIN  26
#define I2S_LRCK_PIN 25
#define I2S_DOUT_PIN 22

// I2S configuration
const i2s_config_t i2s_config = {
  .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
  .sample_rate = 44100,
  .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
  .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT, // Stereo
  .communication_format = I2S_COMM_FORMAT_STAND_I2S,
  .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
  .dma_buf_count = 8,
  .dma_buf_len = 64,
  .use_apll = true, // Use APLL for more accurate clock (better audio)
  .tx_desc_auto_clear = true
};

const i2s_pin_config_t pin_config = {
  .bck_io_num = I2S_BCK_PIN,
  .ws_io_num = I2S_LRCK_PIN,
  .data_out_num = I2S_DOUT_PIN,
  .data_in_num = I2S_PIN_NO_CHANGE // No input (DAC only)
};

void setup() {
  Serial.begin(115200);
  
  // Initialize I2S
  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pin_config);
  i2s_zero_dma_buffer(I2S_NUM_0);
  
  Serial.println("PCM5102 I2S DAC initialized at 44100Hz/16-bit stereo");
}

// Generate a 440Hz sine wave test tone
void loop() {
  const int FREQ = 440; // A4 note
  const int SAMPLE_RATE = 44100;
  const int SAMPLES_PER_CYCLE = SAMPLE_RATE / FREQ; // 100 samples
  const float AMPLITUDE = 0.5; // 50% volume
  
  static int16_t sineBuffer[200]; // Buffer for one full cycle
  
  // Pre-compute sine wave
  for (int i = 0; i < SAMPLES_PER_CYCLE; i++) {
    float angle = 2.0 * PI * i / SAMPLES_PER_CYCLE;
    sineBuffer[i] = (int16_t)(sin(angle) * 32767.0 * AMPLITUDE);
  }
  
  // Write to I2S (interleaved stereo: L, R, L, R...)
  size_t bytesWritten;
  int16_t stereoBuffer[SAMPLES_PER_CYCLE * 2];
  for (int i = 0; i < SAMPLES_PER_CYCLE; i++) {
    stereoBuffer[i*2] = sineBuffer[i];   // Left channel
    stereoBuffer[i*2+1] = sineBuffer[i]; // Right channel (same for mono tone)
  }
  
  i2s_write(I2S_NUM_0, stereoBuffer, 
            SAMPLES_PER_CYCLE * 2 * sizeof(int16_t),
            &bytesWritten, portMAX_DELAY);
}


// Play WAV file from SPIFFS using ESP32-audioI2S library
// Library install: PlatformIO: earlephilhower/ESP32-audioI2S
// Or: https://github.com/schreibfaul1/ESP32-audioI2S

#include "Audio.h"
#include "SPIFFS.h"

// PCM5102 pins
#define I2S_DOUT 22
#define I2S_BCLK 26
#define I2S_LRC  25

Audio audio;

void setup() {
  Serial.begin(115200);
  
  // Mount SPIFFS
  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS mount failed!");
    return;
  }
  
  // Initialize audio with PCM5102 pins
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(17); // 0-21 scale
  
  // Play WAV from SPIFFS
  // Upload file via Arduino IDE: Sketch → Upload Files
  audio.connecttoFS(SPIFFS, "/welcome.wav");
}

void loop() {
  audio.loop(); // Must be called continuously
}

// Callbacks (optional but useful)
void audio_info(const char *info) {
  Serial.print("Audio info: "); Serial.println(info);
}
void audio_eof_mp3(const char *info) {
  Serial.println("Track ended");
  // Play next track here
}