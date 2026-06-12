/*
 * Meowstronaut walkman
 */

#include <SPI.h>
#include <SD.h>
#include <driver/i2s.h>
#include <Adafruit_GFX.h>    
#include<Adafruit_ST7735.h>
#include <AnimatedGIF.h>


#define SD_CS 5

#define I2S_BCK 26
#define I2S_WS 25
#define I2S_DOUT 22

#define TFT_CS    15
#define TFT_RST   17
#define TFT_DC    32
#define TFT_MOSI  13
#define TFT_CLK   16

uint8_t buffer[4096];

File wavFile;

AnimatedGIF gif;
File gifFile;

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_MOSI, TFT_CLK, TFT_RST);

//wav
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


//tft

void setup_tft_display(){
   Serial.begin(9600);
  Serial.println("DHTxx test!");
  tft.initR(INITR_BLACKTAB); // For 1.8" TFT with black tab
  tft.fillScreen(ST77XX_BLACK);
   dht.begin();
 tft.setRotation(1);
  tft.setCursor(45, 60);             // Set position on screen
  tft.setTextColor(ST77XX_BLUE);    // Text color
  tft.setTextSize(2);                // Scale text size
  tft.println("Hello");

  gif.begin(LITTLE_ENDIAN_PIXELS);

  gif.open(
      "/cassette.gif",
      GIFOpenFile,
      GIFCloseFile,
      GIFReadFile,
      GIFSeekFile,
      GIFDraw
  );
}

void * GIFOpenFile(const char *fname, int32_t *pSize)
{
    gifFile = SD.open(fname);

    if (!gifFile)
        return NULL;

    *pSize = gifFile.size();
    return (void *)&gifFile;
}

void GIFCloseFile(void *pHandle)
{
    File *f = static_cast<File *>(pHandle);
    if (f) f->close();
}

int32_t GIFReadFile(GIFFILE *pFile, uint8_t *pBuf, int32_t len)
{
    File *f = static_cast<File *>(pFile->fHandle);

    if (!f)
        return 0;

    return f->read(pBuf, len);
}

int32_t GIFSeekFile(GIFFILE *pFile, int32_t position)
{
    File *f = static_cast<File *>(pFile->fHandle);

    if (!f)
        return 0;

    f->seek(position);

    return position;
}

void GIFDraw(GIFDRAW *pDraw)
{
    uint16_t *line = (uint16_t *)pDraw->pPixels;

    tft.drawRGBBitmap(
        pDraw->iX,
        pDraw->iY,
        line,
        pDraw->iWidth,
        1
    );
}

//setup

void setup()
{
  Serial.begin(115200);

  if(!SD.begin(SD_CS))
  {
    Serial.println("SD failed");
    while(1);
  }

  setupI2S();

  if(openWav("/Wav/mahaganpati.wav"))
  {
    playWav();
  }

  setup_tft_display();
}

void loop()
{
loop()
{
    playOneAudioBuffer();   // ~4096 bytes

    gif.playFrame(true);

    drawSongTitle();

    readButtons();
}
}