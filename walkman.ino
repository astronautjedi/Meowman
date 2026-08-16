/*
 * Meowstronaut walkman
 */

#include <SPI.h>
#include <SD.h>
#include <driver/i2s.h>

//pcm5102a
#define I2S_BCK 26
#define I2S_WS 25
#define I2S_DOUT 33

//sdcard
#define SD_CS   15
#define SD_SCK  14
#define SD_MOSI 13
#define SD_MISO 12

SPIClass hspi(HSPI);

uint8_t buffer[4096];

File wavFile;

struct WAVHeader {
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

void setupI2S()
{
  i2s_config_t config =
  {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = 44100,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 512,
    .use_apll = true,
    .tx_desc_auto_clear = true
  };

  i2s_pin_config_t pins =
  {
    .bck_io_num = I2S_BCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  i2s_driver_install(I2S_NUM_0,&config,0,NULL);
  i2s_set_pin(I2S_NUM_0,&pins);
}

bool openWav(const char* filename)
{
  wavFile = SD.open(filename);

  if(!wavFile)
  {
    Serial.println("Cannot open WAV");
    return false;
  }

  WAVHeader header;

  wavFile.read((uint8_t*)&header,sizeof(header));

  Serial.println("===== WAV INFO =====");
  Serial.printf("Channels: %d\n",header.channels);
  Serial.printf("Sample Rate: %lu\n",header.sample_rate);
  Serial.printf("Bits: %d\n",header.bits_per_sample);
  Serial.printf("Data Size: %lu\n",header.data_size);

  return true;
}

void playWav()
{
  size_t bytesRead;
  size_t bytesWritten;

  while((bytesRead = wavFile.read(buffer,sizeof(buffer))) > 0)
  {
      i2s_write(
          I2S_NUM_0,
          buffer,
          bytesRead,
          &bytesWritten,
          portMAX_DELAY
      );
  }

  wavFile.close();

  Serial.println("Playback finished");
}

void setup()
{
  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("=========================");
  Serial.println("Meowstronaut Walkman");
  Serial.println("=========================");
  
  Serial.println("Initializing HSPI...");

  hspi.begin(
    SD_SCK,
    SD_MISO,
    SD_MOSI,
    SD_CS
  );


  Serial.println("Initializing SD card...");

  if (!SD.begin(SD_CS, hspi))
  {
    Serial.println("SD card initialization FAILED!");

    Serial.println();
    Serial.println("Check wiring:");
    Serial.println("SD SCK  -> GPIO 14");
    Serial.println("SD MISO -> GPIO 12");
    Serial.println("SD MOSI -> GPIO 13");
    Serial.println("SD CS   -> GPIO 15");

  }

  Serial.println("SD card initialized successfully!");

  setupI2S();

  if(openWav("/mahaganpati.wav"))
  {
    playWav();
  }
}

void loop()
{
}