#!/usr/bin/env python3
"""ESP32 Mini OS MP4 converter + LAN uploader.
Creates firmware-compatible MVID .VID (128x64, 1-bit XBM) and optional paired .MP3.
"""
from pathlib import Path
import os, shutil, subprocess, tempfile, threading, time, socket
from flask import Flask, request, render_template_string, jsonify
import cv2
import numpy as np
import imageio_ffmpeg
from werkzeug.utils import secure_filename

APP_DIR = Path(__file__).resolve().parent
OUT_DIR = APP_DIR / "Converted"
OUT_DIR.mkdir(exist_ok=True)
app = Flask(__name__)
app.config['MAX_CONTENT_LENGTH'] = 1024 * 1024 * 1024  # up to 1 GB source file

PAGE = r"""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ESP32 Mini OS MP4 Converter</title><style>
*{box-sizing:border-box}body{margin:0;background:#0b1020;color:#eef4ff;font:15px system-ui,Arial}.wrap{max-width:760px;margin:32px auto;padding:18px}.card{background:#17243b;border:1px solid #344767;border-radius:18px;padding:22px;margin:14px 0}h1{font-size:24px}p,small{color:#aab9d3;line-height:1.5}label{display:block;margin:14px 0 6px;color:#b8c8e2}input{width:100%;padding:12px;border-radius:10px;border:1px solid #405777;background:#0b1528;color:white}button{margin-top:16px;background:linear-gradient(120deg,#62d9ff,#8ba1ff);border:0;border-radius:10px;padding:13px 18px;font-weight:800;cursor:pointer}.muted{color:#aab9d3}.log{white-space:pre-wrap;background:#091426;padding:14px;border-radius:10px;min-height:50px;overflow-wrap:anywhere}.ok{color:#63e6a8}.err{color:#ff8290}.tip{font-size:13px}</style></head><body><div class="wrap"><h1>🎬 ESP32 Mini OS — MP4 Converter</h1><p>Convert MP4 into the ESP32 Mini OS monochrome movie format and upload it to the SD card over Wi-Fi.</p><div class="card"><form id="f"><label>MP4 video file</label><input type="file" name="video" accept=".mp4,.m4v,.mov,.avi,.mkv" required><label>ESP32 IP address</label><input name="esp32" placeholder="e.g. 192.168.2.166" required><label>Frame rate (1–20 FPS; recommended 5)</label><input name="fps" type="number" min="1" max="20" value="5" required><label>Video contrast threshold (0–255; 128 recommended)</label><input name="threshold" type="number" min="0" max="255" value="128" required><button id="go">Convert and Send to ESP32</button></form></div><div class="card"><b>Conversion status</b><div id="log" class="log">Ready. Select a video and enter your ESP32 IP.</div><p class="tip">Keep your PC and ESP32 connected to the same 2.4 GHz Wi-Fi. The ESP32 stores files in /MOVIES. Audio is converted to MP3 when the source contains an audio track.</p></div></div><script>
const form=document.getElementById('f'),log=document.getElementById('log'),btn=document.getElementById('go');form.addEventListener('submit',async e=>{e.preventDefault();btn.disabled=true;btn.textContent='Converting…';log.textContent='Uploading source video to PC converter…';try{const r=await fetch('/convert',{method:'POST',body:new FormData(form)});const d=await r.json();if(!r.ok)throw new Error(d.error||'Conversion failed');log.innerHTML='';const lines=[d.message,...(d.details||[])];log.textContent=lines.join('\n');log.className='log ok';}catch(e){log.textContent='ERROR: '+e.message;log.className='log err';}finally{btn.disabled=false;btn.textContent='Convert and Send to ESP32';}});
</script></body></html>"""

@app.get('/')
def home(): return render_template_string(PAGE)

def multipart_upload(url, filepath):
    import urllib.request, uuid
    boundary='----MiniOS'+uuid.uuid4().hex
    filename=filepath.name
    data=filepath.read_bytes()
    body=(f'--{boundary}\r\nContent-Disposition: form-data; name="file"; filename="{filename}"\r\nContent-Type: application/octet-stream\r\n\r\n').encode()+data+f'\r\n--{boundary}--\r\n'.encode()
    req=urllib.request.Request(url,data=body,headers={'Content-Type':f'multipart/form-data; boundary={boundary}'},method='POST')
    with urllib.request.urlopen(req,timeout=600) as response: return response.status, response.read().decode('utf-8','replace')

def make_vid(input_path, vid_path, fps, threshold):
    cap=cv2.VideoCapture(str(input_path))
    if not cap.isOpened(): raise RuntimeError('OpenCV could not open this video. Try MP4 encoded with H.264.')
    src_fps=cap.get(cv2.CAP_PROP_FPS)
    if not src_fps or src_fps<1: src_fps=25.0
    total=int(cap.get(cv2.CAP_PROP_FRAME_COUNT) or 0)
    duration=total/src_fps if total else 0
    stride=max(1,int(round(src_fps/fps)))
    frames=[]; index=0
    while True:
        ok,frame=cap.read()
        if not ok: break
        if index % stride == 0:
            gray=cv2.cvtColor(frame,cv2.COLOR_BGR2GRAY)
            # Fit full 128x64 canvas while preserving aspect ratio, centered on black.
            h,w=gray.shape; scale=min(128/w,64/h)
            nw=max(1,min(128,int(round(w*scale)))); nh=max(1,min(64,int(round(h*scale))))
            small=cv2.resize(gray,(nw,nh),interpolation=cv2.INTER_AREA)
            canvas=np.zeros((64,128),dtype=np.uint8)
            x=(128-nw)//2; y=(64-nh)//2
            canvas[y:y+nh,x:x+nw]=small
            bits=(canvas>=threshold).astype(np.uint8)
            # U8g2 drawXBMP expects XBM: row-major, least-significant bit first.
            packed=np.packbits(bits,axis=1,bitorder='little').reshape(-1)
            frames.append(packed.tobytes())
        index+=1
    cap.release()
    if not frames: raise RuntimeError('No video frames decoded.')
    with open(vid_path,'wb') as f:
        f.write(b'MVID'); f.write(int(fps).to_bytes(2,'little')); f.write(len(frames).to_bytes(4,'little'))
        for frame in frames: f.write(frame)
    return len(frames),duration

def extract_mp3(input_path, mp3_path):
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    cmd=[ffmpeg,'-y','-i',str(input_path),'-vn','-codec:a','libmp3lame','-b:a','96k','-ar','44100','-ac','2',str(mp3_path)]
    p=subprocess.run(cmd,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    if p.returncode!=0:
        msg=p.stderr[-1800:]
        if 'does not contain any stream' in msg or 'Output file does not contain any stream' in msg:
            return False
        raise RuntimeError('MP3 extraction failed: '+msg)
    return mp3_path.exists() and mp3_path.stat().st_size>0

@app.post('/convert')
def convert():
    if 'video' not in request.files: return jsonify(error='Select a video file.'),400
    up=request.files['video']; esp=request.form.get('esp32','').strip().replace('http://','').replace('https://','').strip('/')
    try: fps=int(request.form.get('fps','5')); threshold=int(request.form.get('threshold','128'))
    except ValueError: return jsonify(error='FPS and threshold must be numbers.'),400
    if not esp or any(c in esp for c in '/?# '): return jsonify(error='Enter a valid ESP32 IP address, for example 192.168.2.166.'),400
    if not 1<=fps<=20 or not 0<=threshold<=255: return jsonify(error='FPS must be 1–20 and threshold 0–255.'),400
    name=Path(secure_filename(up.filename or 'movie.mp4')).stem or 'movie'
    with tempfile.TemporaryDirectory(prefix='minios_') as td:
        td=Path(td); source=td/(name+'.mp4'); vid=td/(name+'.VID'); mp3=td/(name+'.MP3')
        up.save(source)
        try:
            n,dur=make_vid(source,vid,fps,threshold)
            has_audio=extract_mp3(source,mp3)
            base=f'http://{esp}/movieUpload'
            st1,msg1=multipart_upload(base,vid)
            details=[f'VID: {vid.stat().st_size:,} bytes, {n} frames at {fps} FPS.',f'ESP32: {msg1}']
            if has_audio:
                st2,msg2=multipart_upload(base,mp3)
                details += [f'MP3: {mp3.stat().st_size:,} bytes.',f'ESP32: {msg2}']
            else: details.append('No audio track detected; uploaded silent video only.')
            if st1<200 or st1>=300: raise RuntimeError('ESP32 did not accept VID: '+msg1)
            return jsonify(message=f'Conversion and upload complete. Approx source duration: {dur:.1f} seconds.',details=details)
        except Exception as e: return jsonify(error=str(e)),500

if __name__=='__main__':
    print('\nESP32 Mini OS converter is starting...')
    print('Open http://127.0.0.1:5000 on this PC.')
    print('On another device use the PC LAN IPv4 address shown by ipconfig, port 5000.\n')
    app.run(host='0.0.0.0',port=5000,debug=False,threaded=True)
