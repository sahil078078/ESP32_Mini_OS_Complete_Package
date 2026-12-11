/*
  ESP32 MINI OS - REBUILT STABLE BASE
  Board: ESP32-WROOM-32 DevKit V1
  ESP32 Arduino Core: 2.0.17

  Libraries:
    - U8g2 by oliver
    - ESP8266Audio by Earle F. Philhower (1.9.7 recommended)

  Hardware:
    OLED SH1106 I2C: SDA 21, SCL 22
    SD SPI: CS 5, SCK 14, MISO 27, MOSI 13
    One button: GPIO 4 to GND (INPUT_PULLUP)
    MAX98357A: BCLK 18, LRC 19, DIN 23
    MAX98357A VIN: regulated 5V; common GND with ESP32
    Speaker connects only to SPK+ and SPK-.

  Button:
    Short press: next menu item / next file
    Double press: previous menu item
    Long press: select / back
  In an app, short press performs the app action; long press returns home.
*/

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <WebServer.h>
#include <U8g2lib.h>
#include <AudioFileSourceSD.h>
#include <AudioFileSourceICYStream.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>
#include "MiniOS_HTML.h"

// ---------- USER SETTINGS ----------
// Enter your own 2.4 GHz Wi-Fi credentials here.
const char* WIFI_SSID = "MASSIVE_4G";
const char* WIFI_PASSWORD = "mtl$9812";

const char* RADIO_NAME = "Radio Mirchi Masti";
const char* RADIO_URL  = "http://162.244.80.118:9460/stream.mp3";

// ---------- PIN CONFIG ----------
static const int OLED_SDA = 21;
static const int OLED_SCL = 22;
static const int SD_CS = 5;
static const int SD_SCK = 14;
static const int SD_MISO = 27;
static const int SD_MOSI = 13;
static const int BUTTON_PIN = 4;

static const int I2S_BCLK = 18;
static const int I2S_LRC  = 19;
static const int I2S_DOUT = 23;

// Relays intentionally disabled until wiring and active level are confirmed.
#define RELAYS_ENABLED 0

// ---------- OBJECTS ----------
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
WebServer server(80);

AudioGeneratorMP3* mp3 = nullptr;
AudioFileSourceSD* sdSource = nullptr;
AudioFileSourceICYStream* radioSource = nullptr;
AudioOutputI2S* audioOut = nullptr;

enum AppMode {
  MODE_HOME,
  MODE_FILES,
  MODE_MUSIC,
  MODE_RADIO,
  MODE_MOVIES,
  MODE_CLOCK,
  MODE_STOPWATCH,
  MODE_SNAKE,
  MODE_INFO,
  MODE_BOOKS
};

AppMode appMode = MODE_HOME;

const char* menuItems[] = {
  "Movies", "Music Player", "Internet Radio", "File Manager",
  "E-Book Reader", "Clock", "Stopwatch", "Snake Game", "System Info"
};
const int MENU_COUNT = sizeof(menuItems) / sizeof(menuItems[0]);

int menuIndex = 0;
int fileIndex = 0;
String fileList[80];
int fileCount = 0;
String currentPath = "/";
String statusLine = "Starting...";
String nowPlaying = "";
bool sdReady = false;
bool wifiReady = false;
bool audioPaused = false;
bool audioIsRadio = false;
bool audioIsMovie = false;
bool webReady = false;

unsigned long lastButtonChange = 0;
unsigned long pressStart = 0;
unsigned long lastShortRelease = 0;
bool lastButton = HIGH;
bool buttonPressed = false;
bool longHandled = false;
bool pendingSingle = false;

unsigned long stopwatchStart = 0;
unsigned long stopwatchElapsed = 0;
bool stopwatchRunning = false;

uint8_t snakeX[64], snakeY[64];
int snakeLength = 4;
int snakeDX = 1, snakeDY = 0;
int foodX = 8, foodY = 4;
unsigned long lastSnakeMove = 0;
bool snakeStarted = false;

File movieFile;
uint16_t movieFPS = 5;
uint32_t movieFrames = 0;
uint32_t movieFrame = 0;
unsigned long lastMovieFrame = 0;
bool moviePlaying = false;
bool moviePaused = false;
float audioVolume = 0.65f; // 0.00 to 1.00
String uploadDirectory = "/";

// ---------- FORWARD DECLARATIONS ----------
void stopAudio();
void drawHome();
void drawCurrentScreen();
void scanFiles(const String& path);
void playSelectedMusic();
void playRadio();
void startMovie();
void stopMovie();
void handleButtonShort();
void handleButtonDouble();
void handleButtonLong();
void setupWebServer();

// ---------- AUDIO ----------
void stopAudio() {
  // Stop and destroy decoder before its source/output objects.
  if (mp3) {
    if (mp3->isRunning()) mp3->stop();
    delete mp3;
    mp3 = nullptr;
  }
  if (sdSource) {
    delete sdSource;
    sdSource = nullptr;
  }
  if (radioSource) {
    delete radioSource;
    radioSource = nullptr;
  }
  if (audioOut) {
    // ESP8266Audio's I2S output owns the ESP-IDF I2S driver.
    // Explicitly stop/uninstall it before deleting the C++ object;
    // otherwise a later movie/radio start can fail with:
    // "I2S: register I2S object to platform failed".
    audioOut->stop();
    delete audioOut;
    audioOut = nullptr;
  }
  audioPaused = false;
  audioIsRadio = false;
  audioIsMovie = false;
}

bool createAudioOutput() {
  if (audioOut) return true;
  audioOut = new AudioOutputI2S();
  if (!audioOut) {
    Serial.println("[I2S] ERROR: AudioOutputI2S allocation failed");
    return false;
  }
  audioOut->SetPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audioOut->SetGain(audioVolume);
  Serial.println("[I2S] Output object ready; driver starts with decoder");
  return true;
}

bool startSDMP3(const String& path, bool movieTrack = false) {
  stopAudio();
  if (!sdReady || !SD.exists(path)) {
    statusLine = "MP3 file not found";
    return false;
  }
  if (!createAudioOutput()) {
    statusLine = "Audio output error";
    stopAudio();
    return false;
  }

  sdSource = new AudioFileSourceSD(path.c_str());
  if (!sdSource) {
    statusLine = "Audio source memory error";
    stopAudio();
    return false;
  }

  mp3 = new AudioGeneratorMP3();
  if (!mp3 || !mp3->begin(sdSource, audioOut)) {
    Serial.println("[I2S/AUDIO] ERROR: MP3 decoder/output begin failed");
    statusLine = "MP3 start failed";
    stopAudio();
    return false;
  }
  Serial.printf("[AUDIO] MP3 started: %s\n", path.c_str());

  audioIsMovie = movieTrack;
  audioIsRadio = false;
  audioPaused = false;
  nowPlaying = path;
  statusLine = "Playing " + path.substring(path.lastIndexOf('/') + 1);
  return true;
}

void playRadio() {
  stopAudio();
  if (!createAudioOutput()) {
    statusLine = "Audio output error";
    return;
  }

  radioSource = new AudioFileSourceICYStream(RADIO_URL);
  if (!radioSource) {
    statusLine = "Radio memory error";
    stopAudio();
    return;
  }

  mp3 = new AudioGeneratorMP3();
  if (!mp3 || !mp3->begin(radioSource, audioOut)) {
    Serial.println("[I2S/AUDIO] ERROR: radio decoder/output begin failed");
    statusLine = "Radio stream failed";
    stopAudio();
    return;
  }
  Serial.println("[AUDIO] Internet radio started");

  audioIsRadio = true;
  audioPaused = false;
  nowPlaying = RADIO_NAME;
  statusLine = "Radio playing";
}

void audioTask() {
  if (!mp3 || audioPaused) return;

  // If loop() reports completion, release all audio objects once.
  bool running = mp3->loop();
  if (!running) {
    Serial.println("[AUDIO] Playback ended; releasing resources");
    stopAudio();
    statusLine = "Playback finished";
  }
}

// ---------- OLED UI ----------
void drawHeader(const String& title) {
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 10, title.c_str());
  oled.drawHLine(0, 13, 128);
}

void drawHome() {
  oled.clearBuffer();
  drawHeader("ESP32 MINI OS");
  for (int i = 0; i < 4; i++) {
    int idx = (menuIndex + i) % MENU_COUNT;
    int y = 27 + i * 11;
    if (i == 0) {
      oled.drawBox(0, y - 9, 128, 11);
      oled.setDrawColor(0);
    }
    oled.drawStr(3, y, menuItems[idx]);
    if (i == 0) oled.setDrawColor(1);
  }
  oled.sendBuffer();
}

void drawMessage(const String& title, const String& a = "",
                 const String& b = "", const String& c = "") {
  oled.clearBuffer();
  drawHeader(title);
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 28, a.c_str());
  oled.drawStr(0, 40, b.c_str());
  oled.drawStr(0, 52, c.c_str());
  oled.sendBuffer();
}

void drawFilesScreen(const String& title) {
  oled.clearBuffer();
  drawHeader(title);
  if (fileCount == 0) {
    oled.drawStr(0, 30, "No files found");
  } else {
    for (int i = 0; i < 4; i++) {
      int idx = (fileIndex + i) % fileCount;
      if (i == 0) {
        oled.drawBox(0, 17, 128, 12);
        oled.setDrawColor(0);
      }
      String name = fileList[idx].substring(fileList[idx].lastIndexOf('/') + 1);
      if (name.length() > 20) name = name.substring(0, 20);
      oled.drawStr(2, 27 + i * 11, name.c_str());
      if (i == 0) oled.setDrawColor(1);
    }
  }
  oled.sendBuffer();
}

void drawCurrentScreen() {
  switch (appMode) {
    case MODE_HOME: drawHome(); break;
    case MODE_FILES: drawFilesScreen("FILE MANAGER"); break;
    case MODE_MUSIC:
      drawMessage("MUSIC PLAYER", nowPlaying, statusLine, "Short: play next");
      break;
    case MODE_RADIO:
      drawMessage("INTERNET RADIO", RADIO_NAME, statusLine, "Short: play/stop");
      break;
    case MODE_MOVIES:
      drawFilesScreen("MOVIES");
      break;
    case MODE_CLOCK: {
      struct tm t;
      if (getLocalTime(&t, 10)) {
        char buf[24];
        strftime(buf, sizeof(buf), "%H:%M:%S", &t);
        drawMessage("CLOCK", String(buf), "Date:", String(t.tm_mday) + "/" + String(t.tm_mon + 1) + "/" + String(t.tm_year + 1900));
      } else drawMessage("CLOCK", "Waiting for network time");
      break;
    }
    case MODE_STOPWATCH: {
      unsigned long ms = stopwatchElapsed;
      if (stopwatchRunning) ms += millis() - stopwatchStart;
      char buf[24];
      snprintf(buf, sizeof(buf), "%02lu:%02lu.%02lu",
               ms / 60000, (ms / 1000) % 60, (ms / 10) % 100);
      drawMessage("STOPWATCH", String(buf),
                  stopwatchRunning ? "Running" : "Stopped",
                  "Short: start/stop");
      break;
    }
    case MODE_SNAKE:
      drawMessage("SNAKE GAME", "Short: turn", "Double: turn left", "Long: exit");
      break;
    case MODE_INFO: {
      String ip = wifiReady ? WiFi.localIP().toString() : "Offline";
      String card = sdReady ? String(SD.cardSize() / 1048576) + " MB" : "Not found";
      drawMessage("SYSTEM INFO", "WiFi: " + ip, "SD: " + card, "Core 2.0.17");
      break;
    }
    case MODE_BOOKS:
      drawFilesScreen("E-BOOKS");
      break;
  }
}

// ---------- SD FILES ----------
void scanFiles(const String& path) {
  fileCount = 0;
  currentPath = path;
  if (!sdReady) return;

  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return;
  }

  File entry = dir.openNextFile();
  while (entry && fileCount < 80) {
    if (!entry.isDirectory()) {
      String name = String(entry.name());
      if (!name.startsWith("/")) {
        if (path == "/") name = "/" + name;
        else name = path + "/" + name;
      }
      fileList[fileCount++] = name;
    }
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
  fileIndex = 0;
}

bool hasExtension(const String& path, const char* ext) {
  String p = path;
  p.toLowerCase();
  String e = String(ext);
  e.toLowerCase();
  return p.endsWith(e);
}

void openSelectedTextBook() {
  if (fileCount == 0) return;
  File f = SD.open(fileList[fileIndex], FILE_READ);
  if (!f) {
    statusLine = "Cannot open book";
    return;
  }
  String text = "";
  for (int i = 0; i < 4 && f.available(); i++) {
    text += f.readStringUntil('\n');
    text += " ";
  }
  f.close();
  drawMessage("E-BOOK PREVIEW", text.substring(0, 20),
              text.substring(20, 40), text.substring(40, 60));
  delay(1200);
}

// ---------- MOVIE PLAYER ----------
void stopMovie() {
  if (movieFile) movieFile.close();
  moviePlaying = false;
  moviePaused = false;
  if (audioIsMovie) stopAudio();
}

void startMovie() {
  if (!sdReady || fileCount == 0) return;
  stopMovie();

  String path = fileList[fileIndex];
  movieFile = SD.open(path, FILE_READ);
  if (!movieFile) {
    statusLine = "Cannot open movie";
    return;
  }

  char magic[4];
  if (movieFile.read((uint8_t*)magic, 4) != 4 ||
      memcmp(magic, "MVID", 4) != 0) {
    movieFile.close();
    statusLine = "Invalid VID header";
    return;
  }

  uint8_t h[6];
  if (movieFile.read(h, 6) != 6) {
    movieFile.close();
    statusLine = "Bad VID header";
    return;
  }

  movieFPS = (uint16_t)h[0] | ((uint16_t)h[1] << 8);
  movieFrames = (uint32_t)h[2] | ((uint32_t)h[3] << 8) |
                ((uint32_t)h[4] << 16) | ((uint32_t)h[5] << 24);
  if (movieFPS < 1 || movieFPS > 20 || movieFrames == 0) {
    movieFile.close();
    statusLine = "Unsupported VID format";
    Serial.println("[MOVIE] ERROR: invalid FPS or frame count");
    return;
  }

  const uint64_t expectedSize = 10ULL + (uint64_t)movieFrames * 1024ULL;
  const uint64_t actualSize = movieFile.size();
  if (actualSize < expectedSize) {
    Serial.printf("[MOVIE] ERROR: incomplete file. Expected %llu bytes, found %llu bytes\n",
                  (unsigned long long)expectedSize,
                  (unsigned long long)actualSize);
    movieFile.close();
    statusLine = "Incomplete movie file";
    return;
  }

  movieFrame = 0;
  lastMovieFrame = millis();
  moviePlaying = true;
  moviePaused = false;
  nowPlaying = path;
  statusLine = "Movie playing";
  Serial.printf("[MOVIE] %s | %u FPS | %lu frames\n", path.c_str(),
                movieFPS, (unsigned long)movieFrames);

  // Start a same-name MP3 track if present.
  String audioPath = path;
  int dot = audioPath.lastIndexOf('.');
  if (dot >= 0) audioPath = audioPath.substring(0, dot);
  audioPath += ".MP3";
  if (SD.exists(audioPath)) startSDMP3(audioPath, true);
}

void movieTask() {
  if (!moviePlaying || moviePaused || !movieFile) return;

  uint32_t interval = 1000UL / movieFPS;
  if (millis() - lastMovieFrame < interval) return;
  lastMovieFrame = millis();

  uint8_t frame[1024];
  size_t bytesRead = movieFile.read(frame, sizeof(frame));
  if (bytesRead != sizeof(frame)) {
    Serial.printf("[MOVIE] ERROR: short frame %lu/%lu, read %u of 1024 bytes\n",
                  (unsigned long)movieFrame, (unsigned long)movieFrames,
                  (unsigned int)bytesRead);
    stopMovie();
    statusLine = "Movie read error";
    return;
  }

  oled.clearBuffer();
  oled.drawXBMP(0, 0, 128, 64, frame);
  oled.sendBuffer();

  movieFrame++;
  if (movieFrame >= movieFrames) {
    stopMovie();
    statusLine = "Movie ended";
  }
}

// ---------- ADVANCED WEB DASHBOARD + REST API ----------
String htmlPage() {
  String page = FPSTR(MINI_OS_HTML);
  page.replace("__IP__", WiFi.localIP().toString());
  return page;
}

void handleRoot() { server.send(200, "text/html; charset=utf-8", htmlPage()); }

String jsonEscape(const String& in) {
  String out; out.reserve(in.length()+8);
  for (size_t i=0;i<in.length();i++) { char c=in[i]; if(c=='\\'||c=='"') { out+='\\'; out+=c; } else if(c=='\n') out+="\\n"; else if(c=='\r') out+="\\r"; else if((uint8_t)c>=32) out+=c; }
  return out;
}

bool validSdPath(String path) {
  path.replace("\\", "/");
  if (!path.startsWith("/")) path = "/" + path;
  if (path.indexOf("..") >= 0 || path.indexOf(':') >= 0) return false;
  return path == "/" || path.startsWith("/MOVIES") || path.startsWith("/MUSIC") || path.startsWith("/BOOKS") || path.startsWith("/RECORDINGS");
}

String cleanSdPath(String path) {
  path.replace("\\", "/");
  while (path.indexOf("//") >= 0) path.replace("//", "/");
  if (!path.startsWith("/")) path = "/" + path;
  while (path.length()>1 && path.endsWith("/")) path.remove(path.length()-1);
  return path;
}

String humanBytes(uint64_t n) {
  if(n<1024) return String((unsigned long)n)+" B";
  if(n<1048576) return String((float)n/1024.0f,1)+" KB";
  if(n<1073741824ULL) return String((float)n/1048576.0f,2)+" MB";
  return String((float)n/1073741824.0f,2)+" GB";
}

void handleApiStatus() {
  uint64_t total=sdReady?SD.cardSize():0, used=sdReady?SD.usedBytes():0;
  uint64_t freeBytes=total>used?total-used:0;
  int percent=total?min(100,(int)((used*100ULL)/total)):0;
  String out="{";
  out += "\"ip\":\""+WiFi.localIP().toString()+"\",\"wifi\":"+String(WiFi.status()==WL_CONNECTED?"true":"false");
  out += ",\"rssi\":"+String(WiFi.status()==WL_CONNECTED?WiFi.RSSI():0);
  out += ",\"sd\":"+String(sdReady?"true":"false");
  out += ",\"used\":\""+humanBytes(used)+"\",\"free\":\""+humanBytes(freeBytes)+"\",\"percent\":"+String(percent);
  out += ",\"status\":\""+jsonEscape(statusLine)+"\",\"playing\":\""+jsonEscape(nowPlaying)+"\"";
  out += ",\"paused\":"+String((audioPaused||moviePaused)?"true":"false")+",\"volume\":"+String((int)(audioVolume*100.0f));
  out += ",\"movie\":"+String(moviePlaying?"true":"false")+",\"frame\":"+String((unsigned long)movieFrame)+",\"frames\":"+String((unsigned long)movieFrames)+"}";
  server.send(200,"application/json",out);
}

void handleApiVolume() {
  if(!server.hasArg("v")){server.send(400,"text/plain","Missing volume");return;}
  int v=constrain(server.arg("v").toInt(),0,100); audioVolume=(float)v/100.0f;
  if(audioOut) audioOut->SetGain(audioVolume);
  server.send(200,"application/json","{\"ok\":true,\"volume\":"+String(v)+"}");
}

void handleApiControl() {
  String cmd=server.arg("cmd");
  if(cmd=="radio"){stopMovie();playRadio();}
  else if(cmd=="stop"){stopMovie();stopAudio();statusLine="Stopped";}
  else if(cmd=="pause"){if(mp3)audioPaused=true;if(moviePlaying)moviePaused=true;statusLine="Paused";}
  else if(cmd=="resume"){if(mp3)audioPaused=false;if(moviePlaying)moviePaused=false;statusLine="Playing";}
  else if(cmd=="home"){stopMovie();stopAudio();snakeStarted=false;appMode=MODE_HOME;statusLine="Ready";drawHome();}
  else if(cmd=="refresh"){statusLine="Status refreshed";}
  else if(cmd=="restart"){server.send(200,"text/plain","Restarting");delay(250);ESP.restart();return;}
  else if(cmd=="play"){
    String path=cleanSdPath(server.arg("file"));
    if(!sdReady||!validSdPath(path)||!SD.exists(path)){server.send(404,"text/plain","File not found or invalid path");return;}
    if(hasExtension(path,".vid")){
      stopMovie();stopAudio();scanFiles("/MOVIES");int found=-1;for(int i=0;i<fileCount;i++)if(fileList[i]==path){found=i;break;}
      if(found<0){server.send(400,"text/plain","Movie must be inside /MOVIES");return;}
      fileIndex=found;appMode=MODE_MOVIES;startMovie();
    } else if(hasExtension(path,".mp3")){stopMovie();startSDMP3(path);}
    else {server.send(415,"text/plain","Only .VID and .MP3 playback is supported");return;}
  } else {server.send(400,"text/plain","Unknown command");return;}
  server.send(200,"application/json","{\"ok\":true,\"status\":\""+jsonEscape(statusLine)+"\"}");
}

void handleApiFiles() {
  if(!sdReady){server.send(500,"application/json","{\"error\":\"SD not ready\"}");return;}
  String path=cleanSdPath(server.arg("dir"));if(!validSdPath(path)){server.send(400,"application/json","{\"error\":\"Invalid folder\"}");return;}
  File dir=SD.open(path);if(!dir||!dir.isDirectory()){if(dir)dir.close();server.send(404,"application/json","{\"error\":\"Folder not found\"}");return;}
  String out="{\"dir\":\""+jsonEscape(path)+"\",\"items\":[";bool first=true;
  File e=dir.openNextFile();while(e){String name=String(e.name());bool isDir=e.isDirectory();uint64_t size=e.size();String full=name;
    if(!full.startsWith("/")){full=(path=="/")?"/"+full:path+"/"+full;}full=cleanSdPath(full);
    if(!first)out+=",";first=false;out+="{\"name\":\""+jsonEscape(name.substring(name.lastIndexOf('/')+1))+"\",\"path\":\""+jsonEscape(full)+"\",\"dir\":"+String(isDir?"true":"false")+",\"size\":"+String((unsigned long)size)+"}";e.close();e=dir.openNextFile();}
  dir.close();out+="]}";server.send(200,"application/json",out);
}

void handleApiDelete() {
  String path=cleanSdPath(server.arg("f"));if(!validSdPath(path)||path=="/"){server.send(400,"text/plain","Invalid path");return;}
  File f=SD.open(path);if(!f){server.send(404,"text/plain","Not found");return;}bool isDir=f.isDirectory();f.close();
  if(isDir){server.send(400,"text/plain","Folder deletion is disabled; delete files individually");return;}
  bool ok=SD.remove(path);server.send(ok?200:500,"text/plain",ok?"Deleted":"Delete failed");
}

File uploadFile;
String uploadTargetPath="";
bool uploadOk=false;
void handleApiUploadData() {
  HTTPUpload& u=server.upload();
  if(u.status==UPLOAD_FILE_START){String dir=cleanSdPath(server.arg("dir"));if(!validSdPath(dir))dir="/";uploadDirectory=dir;
    String fn=u.filename;fn.replace("\\","/");int slash=fn.lastIndexOf('/');if(slash>=0)fn=fn.substring(slash+1);fn.replace("..","");if(!fn.length())fn="upload.bin";
    uploadTargetPath=(uploadDirectory=="/")?"/"+fn:uploadDirectory+"/"+fn;uploadOk=false;
    if(sdReady){if(SD.exists(uploadTargetPath))SD.remove(uploadTargetPath);uploadFile=SD.open(uploadTargetPath,FILE_WRITE);uploadOk=(bool)uploadFile;}
    Serial.println(String("[WEB] Upload start: ")+uploadTargetPath);
  } else if(u.status==UPLOAD_FILE_WRITE){if(uploadFile&&uploadOk){size_t n=uploadFile.write(u.buf,u.currentSize);if(n!=u.currentSize)uploadOk=false;}}
  else if(u.status==UPLOAD_FILE_END){if(uploadFile)uploadFile.close();Serial.println(String("[WEB] Upload end: ")+uploadTargetPath);}
  else if(u.status==UPLOAD_FILE_ABORTED){if(uploadFile)uploadFile.close();if(uploadTargetPath.length()&&SD.exists(uploadTargetPath))SD.remove(uploadTargetPath);uploadOk=false;}
}
void handleApiUploadDone(){if(uploadOk)server.send(200,"text/plain","Uploaded to "+uploadTargetPath);else server.send(500,"text/plain","Upload failed");}

void handleDownload() {
  String path=cleanSdPath(server.arg("f"));if(!validSdPath(path)||!SD.exists(path)){server.send(404,"text/plain","File not found");return;}
  File f=SD.open(path,FILE_READ);if(!f){server.send(500,"text/plain","Open failed");return;}
  String name=path.substring(path.lastIndexOf('/')+1);server.sendHeader("Content-Disposition","attachment; filename=\""+name+"\"");server.streamFile(f,"application/octet-stream");f.close();
}

// Keep the converter's original upload endpoint: it sends .VID and .MP3 separately to /MOVIES.
File movieUploadFile;bool movieUploadAccepted=false;String movieUploadPath="";
void handleMovieUploadData(){HTTPUpload&u=server.upload();if(u.status==UPLOAD_FILE_START){String fn=u.filename;fn.replace("\\","/");int slash=fn.lastIndexOf('/');if(slash>=0)fn=fn.substring(slash+1);String low=fn;low.toLowerCase();movieUploadAccepted=low.endsWith(".vid")||low.endsWith(".mp3");movieUploadPath="/MOVIES/"+fn;if(movieUploadFile)movieUploadFile.close();if(movieUploadAccepted&&sdReady){if(SD.exists(movieUploadPath))SD.remove(movieUploadPath);movieUploadFile=SD.open(movieUploadPath,FILE_WRITE);movieUploadAccepted=(bool)movieUploadFile;}}
  else if(u.status==UPLOAD_FILE_WRITE){if(movieUploadFile&&movieUploadAccepted)movieUploadFile.write(u.buf,u.currentSize);}else if(u.status==UPLOAD_FILE_END){if(movieUploadFile)movieUploadFile.close();}else if(u.status==UPLOAD_FILE_ABORTED){if(movieUploadFile)movieUploadFile.close();if(movieUploadPath.length()&&SD.exists(movieUploadPath))SD.remove(movieUploadPath);movieUploadAccepted=false;}}
void handleMovieUploadDone(){if(movieUploadAccepted)server.send(200,"text/plain","Saved to "+movieUploadPath);else server.send(400,"text/plain","Only .VID and .MP3 files accepted");}

void handleApiMkdir(){
  String path=cleanSdPath(server.arg("dir"));
  if(!validSdPath(path)||path=="/"){server.send(400,"text/plain","Invalid folder path");return;}
  bool ok=SD.exists(path)?false:SD.mkdir(path);
  server.send(ok?200:400,"text/plain",ok?"Folder created":"Folder exists or could not be created");
}

void setupWebServer(){
  server.on("/",HTTP_GET,handleRoot);
  // Legacy routes retained for older bookmarks and converter workflows.
  server.on("/radio",HTTP_GET,[](){playRadio();server.sendHeader("Location","/");server.send(303,"text/plain","Radio started");});
  server.on("/stop",HTTP_GET,[](){stopMovie();stopAudio();statusLine="Stopped";server.sendHeader("Location","/");server.send(303,"text/plain","Stopped");});
  server.on("/files",HTTP_GET,[](){server.sendHeader("Location","/");server.send(303,"text/plain","Open the SD Manager on the dashboard");});
  server.on("/delete",HTTP_GET,handleApiDelete);
  server.on("/upload",HTTP_POST,handleApiUploadDone,handleApiUploadData);
  server.on("/api/status",HTTP_GET,handleApiStatus);
  server.on("/api/volume",HTTP_GET,handleApiVolume);
  server.on("/api/control",HTTP_GET,handleApiControl);
  server.on("/api/files",HTTP_GET,handleApiFiles);
  server.on("/api/delete",HTTP_GET,handleApiDelete);
  server.on("/api/mkdir",HTTP_GET,handleApiMkdir);
  server.on("/api/upload",HTTP_POST,handleApiUploadDone,handleApiUploadData);
  server.on("/download",HTTP_GET,handleDownload);
  server.on("/movieUpload",HTTP_POST,handleMovieUploadDone,handleMovieUploadData);
  server.begin();webReady=true;Serial.println("[WEB] Advanced dashboard started on port 80");
}

// ---------- APP OPEN / BUTTON ----------
void openMenuItem() {
  switch (menuIndex) {
    case 0:
      scanFiles("/MOVIES");
      // Movies menu lists only converted .VID files, never their paired MP3 tracks.
      {
        int writeIndex = 0;
        for (int i = 0; i < fileCount; i++) {
          if (hasExtension(fileList[i], ".vid")) fileList[writeIndex++] = fileList[i];
        }
        fileCount = writeIndex;
        fileIndex = 0;
      }
      appMode = MODE_MOVIES;
      break;
    case 1:
      scanFiles("/MUSIC");
      appMode = MODE_MUSIC;
      break;
    case 2:
      appMode = MODE_RADIO;
      playRadio();
      break;
    case 3:
      scanFiles("/");
      appMode = MODE_FILES;
      break;
    case 4:
      scanFiles("/BOOKS");
      appMode = MODE_BOOKS;
      break;
    case 5:
      appMode = MODE_CLOCK;
      break;
    case 6:
      appMode = MODE_STOPWATCH;
      break;
    case 7:
      appMode = MODE_SNAKE;
      snakeStarted = true;
      break;
    case 8:
      appMode = MODE_INFO;
      break;
  }
  drawCurrentScreen();
}

void handleButtonShort() {
  if (appMode == MODE_HOME) {
    menuIndex = (menuIndex + 1) % MENU_COUNT;
    drawHome();
    return;
  }

  if (appMode == MODE_FILES) {
    if (fileCount) {
      fileIndex = (fileIndex + 1) % fileCount;
      drawFilesScreen("FILE MANAGER");
    }
  } else if (appMode == MODE_MOVIES) {
    if (fileCount) {
      if (moviePlaying) stopMovie();
      fileIndex = (fileIndex + 1) % fileCount;
      drawFilesScreen("MOVIES");
    }
  } else if (appMode == MODE_MUSIC) {
    if (fileCount) {
      fileIndex = (fileIndex + 1) % fileCount;
      playSelectedMusic();
    }
  } else if (appMode == MODE_RADIO) {
    if (mp3) stopAudio();
    else playRadio();
    drawCurrentScreen();
  } else if (appMode == MODE_STOPWATCH) {
    if (stopwatchRunning) {
      stopwatchElapsed += millis() - stopwatchStart;
      stopwatchRunning = false;
    } else {
      stopwatchStart = millis();
      stopwatchRunning = true;
    }
    drawCurrentScreen();
  } else if (appMode == MODE_SNAKE) {
    int old = snakeDX;
    snakeDX = -snakeDY;
    snakeDY = old;
  } else if (appMode == MODE_BOOKS) {
    if (fileCount) {
      fileIndex = (fileIndex + 1) % fileCount;
      openSelectedTextBook();
    }
  }
}

void handleButtonDouble() {
  if (appMode == MODE_HOME) {
    menuIndex = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
    drawHome();
  } else if (appMode == MODE_MOVIES) {
    if (fileCount) {
      if (moviePlaying) stopMovie();
      fileIndex = (fileIndex - 1 + fileCount) % fileCount;
      drawFilesScreen("MOVIES");
    }
  } else if (appMode == MODE_FILES || appMode == MODE_MUSIC || appMode == MODE_BOOKS) {
    if (fileCount) fileIndex = (fileIndex - 1 + fileCount) % fileCount;
    drawCurrentScreen();
  } else if (appMode == MODE_SNAKE) {
    int old = snakeDX;
    snakeDX = snakeDY;
    snakeDY = -old;
  }
}

void handleButtonLong() {
  if (appMode == MODE_HOME) {
    openMenuItem();
    return;
  }

  // In Movies, long press is the primary Play/Stop action.
  // This is intentionally handled before the generic Home shortcut.
  if (appMode == MODE_MOVIES) {
    if (moviePlaying) {
      Serial.println("[BUTTON] Long press: stop movie");
      stopMovie();
      statusLine = "Movie stopped";
    } else {
      Serial.println("[BUTTON] Long press: play selected movie");
      startMovie();
    }
    drawCurrentScreen();
    return;
  }

  // In all other apps, long press returns to Home.
  stopMovie();
  stopAudio();
  snakeStarted = false;
  appMode = MODE_HOME;
  scanFiles("/");
  statusLine = "Ready";
  drawHome();
}

void playSelectedMusic() {
  if (fileCount == 0) {
    statusLine = "No music files";
    return;
  }
  String p = fileList[fileIndex];
  if (hasExtension(p, ".mp3")) startSDMP3(p);
  else statusLine = "Selected file is not MP3";
  drawCurrentScreen();
}

void buttonTask() {
  bool reading = digitalRead(BUTTON_PIN);
  unsigned long now = millis();

  if (reading != lastButton && now - lastButtonChange > 35) {
    lastButtonChange = now;
    lastButton = reading;

    if (reading == LOW) {
      buttonPressed = true;
      pressStart = now;
      longHandled = false;
    } else if (buttonPressed) {
      buttonPressed = false;
      unsigned long duration = now - pressStart;
      if (duration < 800 && !longHandled) {
        if (pendingSingle && now - lastShortRelease < 400) {
          pendingSingle = false;
          handleButtonDouble();
        } else {
          pendingSingle = true;
          lastShortRelease = now;
        }
      }
    }
  }

  if (buttonPressed && !longHandled && now - pressStart >= 800) {
    longHandled = true;
    pendingSingle = false;
    handleButtonLong();
  }

  if (pendingSingle && now - lastShortRelease >= 400) {
    pendingSingle = false;
    handleButtonShort();
  }
}

// ---------- SNAKE ----------
void initSnake() {
  snakeLength = 4;
  for (int i = 0; i < snakeLength; i++) {
    snakeX[i] = 5 - i;
    snakeY[i] = 4;
  }
  snakeDX = 1;
  snakeDY = 0;
  foodX = random(2, 15);
  foodY = random(2, 7);
  lastSnakeMove = millis();
}

void snakeTask() {
  if (!snakeStarted || millis() - lastSnakeMove < 350) return;
  lastSnakeMove = millis();

  for (int i = snakeLength - 1; i > 0; i--) {
    snakeX[i] = snakeX[i - 1];
    snakeY[i] = snakeY[i - 1];
  }
  snakeX[0] += snakeDX;
  snakeY[0] += snakeDY;

  if (snakeX[0] < 0 || snakeX[0] > 15 ||
      snakeY[0] < 1 || snakeY[0] > 7) {
    initSnake();
    return;
  }

  if (snakeX[0] == foodX && snakeY[0] == foodY && snakeLength < 63) {
    snakeLength++;
    snakeX[snakeLength - 1] = snakeX[snakeLength - 2];
    snakeY[snakeLength - 1] = snakeY[snakeLength - 2];
    foodX = random(2, 15);
    foodY = random(2, 7);
  }

  oled.clearBuffer();
  drawHeader("SNAKE");
  for (int i = 0; i < snakeLength; i++)
    oled.drawBox(snakeX[i] * 8, snakeY[i] * 8, 6, 6);
  oled.drawDisc(foodX * 8 + 3, foodY * 8 + 3, 2);
  oled.sendBuffer();
}

// ---------- SETUP ----------
void setup() {
  Serial.begin(115200);
  delay(700);
  Serial.println("\n[BOOT] ESP32 MINI OS starting");

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Wire.begin(OLED_SDA, OLED_SCL);
  oled.begin();
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 20, "ESP32 MINI OS");
  oled.drawStr(0, 38, "Starting...");
  oled.sendBuffer();
  Serial.println("[BOOT] OLED OK");

  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  sdReady = SD.begin(SD_CS, SPI, 4000000);
  Serial.println(sdReady ? "[BOOT] SD OK" : "[BOOT] SD FAILED");

  if (sdReady) {
    SD.mkdir("/MOVIES");
    SD.mkdir("/MUSIC");
    SD.mkdir("/BOOKS");
    SD.mkdir("/RECORDINGS");
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("[BOOT] WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 12000) {
    delay(250);
    Serial.print(".");
  }
  wifiReady = WiFi.status() == WL_CONNECTED;
  Serial.println(wifiReady ? "\n[BOOT] WiFi connected" : "\n[BOOT] WiFi offline");

  if (wifiReady) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    setupWebServer();
  }

  randomSeed(esp_random());
  initSnake();
  scanFiles("/");
  appMode = MODE_HOME;
  drawHome();

  Serial.println("[BOOT] Mini OS ready");
  Serial.print("[BOOT] IP: ");
  Serial.println(wifiReady ? WiFi.localIP().toString() : "offline");
}

// ---------- MAIN LOOP ----------
void loop() {
  buttonTask();

  if (webReady) server.handleClient();

  audioTask();
  movieTask();

  if (appMode == MODE_CLOCK && millis() % 1000 < 20) drawCurrentScreen();
  if (appMode == MODE_STOPWATCH && millis() % 100 < 20) drawCurrentScreen();
  if (appMode == MODE_SNAKE) snakeTask();

  delay(1);
}
