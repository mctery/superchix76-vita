# วิธีที่ใช้พอร์ต

แปลงโค้ด x86 เป็น C++ ล่วงหน้า (static recompilation) แบบเดียวกับพอร์ต NFS ด้วยตัวแปลงและรันไทม์ของ [UG1VITA](https://github.com/NDRWhun/UG1VITA) (MIT ซอร์สรุ่น 1.0.2 อยู่นอก repo ที่ `../vita/nfs/source/ug1/`) แล้วเขียน `did3d.dll` ฉบับ Vita ขึ้นมาแทน จึงไม่ต้องจำลอง DirectX 6 ทั้งระบบ

- แปลง 4 ไฟล์ตามเดิมโดยไม่แพตช์: `HotChix2.exe`, `d5use.dll`, `d5usex.dll`, `disw8R.dll`
- ระบบเช็คแผ่นถูกแปลงมาทั้งชุดและทำงานตามปกติ โดยไดรฟ์ D: อ่านจากอิมเมจแผ่นของผู้ใช้ **ห้ามเขียน `D5AppIsLocked` ให้ตอบผ่านเฉยๆ**
- แก้ข้อมูลในหน่วยความจำจุดเดียว: ตารางความละเอียดที่ `0x4bc158` เปลี่ยน 1024x768 เป็น 960x544 ให้เลือกได้ใน Options ภาพแข่งจึงไม่ยืด

โค้ดของพอร์ตอยู่ใน `port/`:

| ไฟล์ | หน้าที่ |
|---|---|
| `generate_sc76.py` | แปลงไฟล์เกมของผู้ใช้เป็น C++ ลง `generated/` (ห้ามแจก) |
| `build.py` | คอมไพล์เป็น `build/sc76.vpk` |
| `src/port/main.cpp` | จุดเริ่ม: ตรวจ SHA-256 ของไฟล์เกม, ใส่แผ่น, ตั้งค่าครั้งแรก (Joystick และ 960x544) |
| `src/port/did3d.cpp` | ตัววาดภาพแทน `did3d.dll` |
| `src/port/disc.cpp`, `cdaudio.cpp` | ไดรฟ์ D: และเครื่องเล่นเพลง CD จากไฟล์ `.cue` + `.bin` |
| `src/port/wave.cpp`, `winapi_extra.cpp` | อ่าน WAV, ถอด IMA ADPCM, ฟังก์ชัน Windows ที่รันไทม์เดิมไม่มี |
| `src/port/input.cpp` | ปุ่ม จอสัมผัส และสคริปต์ทดสอบ |
| `src/port/mainloop.cpp` | งานที่ทำทุกรอบของเกม: บันทึก Options และความคืบหน้า, ไม่วาดลูกศรเมาส์, รู้ว่าอยู่หน้า Options |
| `src/port/fastdraw.cpp`, `fastlight.cpp`, `fastlamps.cpp`, `fastworld.cpp` | ฟังก์ชันของเกม 24 ตัวที่กินเวลามากที่สุดตอนแข่ง เขียนใหม่ด้วย NEON ให้ผลตรงกับโค้ดที่แปลงทุกบิต (ดู [ความเร็ว](3-testing.md#ความเร็วและวิธีตรวจ)) |
| `src/port/fastload.cpp` | อีก 13 ตัวที่กินเวลาตอนโหลด และช่วงสำรวจสนามที่ไม่แสดงบนจอ (ดู [บนเครื่องจริง](4-on-the-vita.md)) |
| `src/port/preload.cpp` | อ่านไฟล์เกมทั้งโฟลเดอร์ `data` เข้าหน่วยความจำในเบื้องหลัง และบันทึกเวลาโหลดลง log |
| `src/port/pictures.cpp` | แตกภาพ JPEG ล่วงหน้าบนคอร์ที่ว่าง ด้วย libjpeg-turbo ใน `src/third_party/jpeg/` |
| `src/port/guestcode.h`, `neon.h` | ตัวช่วยของไฟล์ `fast*.cpp` |
| `src/port/filecheck.cpp` | ตรวจว่าไฟล์เกมครบ ถ้าขาดจะบอกชื่อไฟล์บนจอ |
| `src/port/record.cpp`, `snapshot.cpp` | เครื่องมือเทียบภาพทุกเฟรมและวัดเวลา (ปิดไว้ปกติ) |
| `src/port/notice.cpp` | ข้อความบนจอ: ไฟล์เกมหรือแผ่นขาด และกล่องข้อความของเกม |
| `src/port/autopilot.cpp` | ขับรถเองตามถนน ใช้เฉพาะตอนเทส |
| `src/port/calltrace.cpp`, `functiontrace.cpp` | เครื่องมือไล่บั๊ก (ปิดไว้ปกติ) |
| `src/lib/` | รันไทม์ Win32 ของ UG1VITA ที่แก้เพิ่ม: DirectSound 3D, DirectInput, ไดรฟ์ CD, รอเธรด, ระดับเสียงรวม |
| `../livearea/` | ไอคอนและภาพ LiveArea ที่ทำจากภาพในเกมล้วน ตามที่ผู้ใช้ขอ (`scripts/livearea.py`) ตัว VPK จึงมีภาพของเกมอยู่ **ใช้ส่วนตัว ห้ามแจก** |
| `assets/` | ภาพ LiveArea แบบกลางๆ ที่วาดเอง ใช้เมื่อไม่มี `../livearea/` |
