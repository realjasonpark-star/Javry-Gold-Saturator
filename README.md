# Javry Gold Saturator (VST3)

> **Master Analog Saturation Converter** · Discrete Class-A + Transformer Flux + Lavry Gold style Soft Saturation
> 8x half-band FIR oversampling · ISO 226 equal-loudness auto-gain · 1U brushed-gold rack UI
> Windows x64 VST3 / Standalone · JUCE 8.0.4 · C++20

재선님의 네 번째 VST3 플러그인 **Javry Gold Saturator**입니다.
Lavry Gold AD122-96 MX 1U 랙 전면 패널 사진을 1:1 오마주한 **브러시드 아노다이징 골드** 패널에,
오른쪽에 **SATURATION 노브 단 1개(0.0 ~ +12.0 dB)**, 왼쪽에 **37단계 듀얼 LED 레벨 미터(LEFT/RIGHT)**,
가운데에 **상태 LED 6개**와 **녹색 백라이트 도트매트릭스 LCD**를 배치했습니다.
DSP는 64-bit `double` 회로 수식 모델 + 8x 오버샘플링 + ISO 226 등청감 보정 오토 게인으로 설계했습니다.

---

## 1. 한눈에 보기

| 항목 | 내용 |
|---|---|
| 제품명 | **Javry Gold Saturator** |
| 제조사 / 브랜드 | `JasonPark Audio` / `Javry Audio` |
| 플러그인 코드 | `Jgsa` (제조사 코드 `Jprk`, `com.jasonparkaudio.javrygoldsaturator`) |
| 포맷 | VST3 / Standalone (Windows x64), Stereo In/Out (Mono In/Out 지원) |
| 버전 | 1.0.0 |
| 컨트롤 | **SATURATION 노브 1개** (`saturationDb`, 0.0 ~ +12.0 dB, 0.1 dB 스텝, 기본 0.0) |
| 내부 처리 | **64-bit `double`** 전 구간 · 8x/4x/2x/1x 자동 오버샘플링 (내부 레이트 항상 ~352.8–384 kHz) |
| 레이턴시 | 8x: **224 샘플** (44.1k 5.08 ms / 48k 4.67 ms) · 4x: 192 (2.18 / 2.00 ms) · 2x: 128 (0.73 / 0.67 ms) · 1x: 0 |
| 안티에일리어싱 | 하프밴드 FIR 257탭 · Kaiser β=10.5 · 스톱밴드 ≤ −107.5 dB · 측정 폴드백 억제 107–121 dB |
| 검증 | C++ DSP 테스트 **129 / 129 통과** (Zig Clang 22, JUCE 헤더 컴파일 오류 0 · 경고 0) |
| 상태 | 소스·UI 프리뷰 완성. **GitHub 푸시·빌드는 승인 후 진행** |

---

## 2. UI 구성 (디자인 그리드 2048 × 256, 실사 골드 1U 전면 패널 사진 기반)

배경(`Resources/panel_bg.png`, 2048×256 RGB)은 골드 1U 전면 패널 **실사 사진**을 리터칭한 것입니다.
브러시드 골드 질감·랙 이어/장착 슬롯·육각 나사·`MASTER ANALOG SATURATION CONVERTER` / `GOLD SATURATOR` /
`Jasonpark` 스크립트 로고·인쇄 문구는 그대로 살리고, **실시간 요소 자리만 비워** 두었습니다 —
꺼진 LED 홈 37×2 + 상태 LED 6개, 깨끗한 녹색 백라이트 LCD, 포인터 없는 블랙 메탈 노브 캡.
에디터는 창 크기를 바꿔도 2048:256 비율이 고정됩니다(기본 1536×192, 범위 1024–3072 폭).
사진 리터칭 내역: 중복 `-45` 눈금 → `-40`, 중복 `-23`·누락 `-20` 정리(`-23, -22, -21, -20, -19`),
상태 LED 라벨 `44864` → `44/88`, 노브 라벨 `+2`/`+8` → `+3`/`+9`(해당 1 dB 눈금 위치로 이동),
우측 골드 패널의 스파클 워터마크 제거.

### 왼쪽 — 듀얼 LED 레벨 미터 (LEFT / RIGHT)
- 사진과 동일한 37단계 눈금: `-∞, -55, -50, -45, -40, -35, -30, -29, -28, … -2, -1, 0`
  (초록 `-∞ ~ -11` · 노랑 `-10 ~ -7` · 빨강 `-6 ~ 0 dBFS`)
- `0 dBFS = 0.00 dB` 기준 (실효 피크 보간으로 ±0.03 dB 정확도), 어택 즉시 · 릴리즈 20 dB/s ·
  **1.5초 피크 홀드**(약간 낮은 밝기) · 꺼질 때 85 ms 잔광
- 왼쪽 `GAIN` 트림 포인트 2개와 `LEFT`/`RIGHT` 브래킷은 사진과 같은 장식 인쇄

### 가운데 — 상태 LED 컬럼 (6개)
| LED | 점등 조건 |
|---|---|
| **44/88** | 호스트 샘플레이트가 44.1 / 88.2 kHz |
| **48/96** | 그 외 (48 / 96 kHz 및 176.4 / 192 / 352.8 / 384 kHz = "48/96+") |
| **EXT** | 비표준(가변) 외부 클럭 샘플레이트 감지 시 |
| **LOCK** | 내부 오버샘플링 필터 락 (DSP 준비 완료) |
| **20+** | 새추레이션 활성 (SATURATION > 0 dB) |
| **MAX** | 출력 피크가 0 dBFS 부근(−0.3 dBFS 이상)에 도달 |

### 중우측 — 녹색 백라이트 LCD (도트매트릭스 5×7 폰트 내장)
- **1행 (큼)**: `SAT: +3.5 dB` — 노브 값 즉시 반영 (0.0 ~ +12.0 dB, 0.1 단위)
- **2행**: `48.0kHz 8xOS 64BIT EQ-L` — 실제 호스트 샘플레이트 · 오버샘플링 배수 · 64-bit 내부 연산 · EQ-L(ISO 226 등청감 오토 게인)

### 오른쪽 — 단일 SATURATION 노브
- 실사 사진의 노브 베젤 위에 **정밀 로터리 노브 1개** (`SATURATION`, 0.0 ~ +12.0 dB)
- 스케일: 사진 눈금 실측 기준 129.3°(0 dB, 왼쪽 아래) → 270.0°(+6 dB, 위) → 411.3°(+12 dB, 오른쪽 아래),
  13개 눈금 = 1 dB씩, 라벨 `0 / +3 / +6 / +9 / +12`
- 아이보리 포인터: 노브 바디(배경 사진) 위에 값 각도로만 회전. **호버 시 절대 흔들리지 않음**
- 조작: 세로/가로 드래그, **마우스 휠**, **더블클릭 → 0.0 dB 리셋**

---

## 3. DSP 설계 (White-box 회로 수식 모델 + 등청감)

신호 경로 (`Source/JavryGoldDsp.h`, 전 구간 `double`):

1. **오버샘플링 (Linear-Phase Half-band FIR, 257탭, Kaiser β=10.5, 컷오프 0.25 cyc)**
   - 호스트 44.1 / 48 kHz → **8x** (352.8 / 384 kHz) · 88.2 / 96 kHz → **4x** · 176.4 / 192 kHz → **2x** · 352.8 / 384 kHz → **1x**
   - 통과대역 리플 0.00003 dB (0–0.227 cyc), 0.273 cyc 이상 스톱밴드 **−109 dB**
   - 업/다운 각 단이 64/32/16 호스트 샘플 지연 → 총 레이턴시 **224 / 192 / 128 / 0 샘플**, `setLatencySamples()`로 정확히 보고
2. **드라이브 게인** `G = 10^((SATURATION dB + 채널 공차)/20)`
3. **프리엠퍼시스 / 디엠퍼시스 (정확한 대수적 역필터 쌍)**
   - LOW SHELF **+1.2 dB @ 150 Hz** · BELL **+2.0 dB @ 3.2 kHz (Q 0.9)** · HIGH SHELF **+2.5 dB @ 6.5 kHz**
   - 코어 뒤의 디엠퍼시스가 정확한 역전달함수 → **소신호는 전 주파수 0.000 dB**, 새추레이션으로 생긴 2~4 kHz / 6.5 kHz 이상 배음은 되돌려져 유리처럼 매끄럽고 귀가 편안함
4. **Discrete Class-A 입력단 (비대칭 트랜스컨덕턴스)**
   - `y = (tanh(a·x + b) − tanh(b)) · cosh²(b)/a`, `a = 0.09`, `b = 0.009` (채널별 ±3% 바이어스 공차)
   - 0 dB에서도 짝수(2차) 중심의 미세한 따뜻함, 드라이브와 함께 매끄럽게 증가
5. **Transformer Core / Magnetic Flux 모델**
   - `φ(s) = x(s)/(s + ωc)` (ωc = 2π·2.5 Hz 누설 적분기) → 100 Hz 기준 자속 정규화 `φₙ = 40·φ`
   - `y = x − kF · φₙ³ / (1 + (φₙ/φs)²)`, `kF = 0.001`, `φs = 2.5`
   - 저역으로 갈수록 자속이 커져 **저역이 단단하게 눌리고(밀도)** 고역은 맑게 유지
6. **Lavry Gold "Soft Saturation" 최종 전달 곡선 (C² 연속, 비대칭 ±5%)**
   - `u = x / C±`, `y = C± · u / (1 + |u|⁸)^(1/8)`, `C = 2.45`
   - 0 dBFS 직전에서 하드 클리핑 없이 테이프처럼 매끄럽게 수렴, +12 dB에서도 파쇄음 없는 크리미한 압축
7. **2.5 Hz 1차 DC 블로커 (TPT 하이패스)** — 비대칭 회로의 DC 성분 제거 (20 Hz 손실 −0.067 dB는 오토 게인이 보정)
8. **ISO 226:2003 등청감 보정 오토 게인 (Equal-Loudness Matched Auto-Gain)**
   - ISO 226 60/70/80 phon 평균 감도 곡선(1 kHz = 0 dB, 20 Hz–10 kHz)을 **6단 RBJ 필터**로 구현
     (29개 1/3 옥타브 밴드 기준 rms **0.41 dB** @44.1/48k, 최대 0.8 dB)
   - 드라이브의 정적 1/G 보상 + ISO 226 가중 음량을 건조 입력과 맞추는 느린 서보 (τ 0.30 s)
   - 노브를 올려도 단순히 커져서 좋게 들리는 착시 없이 **지각 음량이 일정** (측정 편차 ±0.03 dB)
9. **스테레오 컴포넌트 오차 (Stereo Tolerance)**
   - L/R 게인 **+0.03 / −0.03 dB**, 바이어스 ±3%, 코어 ±0.6%, 소프트 새추레이션 비대칭 ±2% — 마스터링 정밀도를 해치지 않는 미세한 입체감
10. **호스트 레이트 소프트 출력 천장 (C²)** — |x| ≤ 1.0 완전 투명, 0 dBFS 초과분은 점근 1.15로 매끄럽게 수렴 (하드 클리핑 0건)

**실시간 안전성**: `processBlock` 내 메모리 할당 0 · 락 0 (prepare에서 모든 버퍼 선할당) · `ScopedNoDenormals` · NaN/Inf 입력 방어 · 파라미터 20 ms 스무딩.

**CPU 부하** (Zig Clang -O2, 싱글코어, 5초 스테레오 노이즈 기준): 44.1k 15.4% · 48k 16.9% · 96k 15.6%.

---

## 4. 수치 검증 결과 (`tests/dsp_test.cpp`, **129 / 129 통과**)

```
zig c++ -std=c++20 -O2 -I Source tests/dsp_test.cpp -o JavryGoldDspTest && ./JavryGoldDspTest
```

| 항목 | 결과 |
|---|---|
| 하프밴드 FIR 설계 | DC 이득 1.000000, 대칭 오차 0, 통과대역 리플 0.00003 dB, 0.25 cyc −6.02 dB, 스톱밴드 **−107.5 dB** |
| 오버샘플링 · 레이턴시 | 44.1k/48k 8x → 224 샘플 · 88.2k/96k 4x → 192 · 176.4k/192k 2x → 128 · 352.8k/384k 1x → 0, **임펄스 피크 위치 = 보고 레이턴시 정확히 일치** |
| 0 dB 투명성 (48k) | 주파수 응답 20 Hz–20 kHz **+0.030 dB 평탄** (L 채널 공차, 편차 < 0.001 dB) · 1 kHz THD: −6 dBFS **0.0243 %** · −3 dBFS **0.0404 %** · 0 dBFS **0.0747 %** (모두 기준 이내) |
| 드라이브 스윕 (1 kHz, −6 dBFS) | +0 dB: THD 0.024 % (H2 0.019 / H3 0.015) → +3: 0.040 % → +6: 0.074 % → +9: 0.199 % → **+12: 1.204 % (H2 0.481 / H3 1.039, H2/H3 0.463)** — THD·2차·3차 모두 단조 증가 |
| 피크 · 클리핑 | +12 dB 출력 피크 0.498 (0 dBFS 이내) · 0 dBFS +12 dB → 피크 0.883, THD 13.9 %, NaN/Inf 0건, 하드 클리핑 0건 |
| 에일리어싱 억제 (15 kHz + 드라이브) | 44.1k +6/+12 dB: 폴드백 3차 **−170.8 / −142.0 dBc** (OS 없음 대비 **116–117 dB** 억제) · 48k: **−164.2 / −148.4 dBc** (107–122 dB 억제) |
| ISO 226 가중 필터 | 1 kHz = 0.000 dB · rms **0.40 dB** @44.1/48k (최대 0.81 dB) · rms 0.61 dB @96k |
| 등청감 오토 게인 | 100 Hz / 1 kHz / 4 kHz / 8 kHz × +3/+6/+12 dB **가중 음량 편차 ±0.03 dB** (기준 ±0.5) · +12 dB에서 크레스트 팩터 1.414 → 1.405로 압축 |
| DC 블로킹 (2.5 Hz) | DC 0.25 입력 1초 후 평균 **2.8e−7** · +12 dB 비대칭 포화 후 DC 오프셋 **9.1e−11** |
| LED 미터 | 37세그먼트 표 · 0 dBFS → **+0.028 dB** · −20 dBFS → −19.97 dB · 릴리즈 20 dB/s · 1.5초 피크 홀드 후 해제 |
| 스테레오 공차 | L−R = **+0.060 dB** (+0.03/−0.03) · 채널별 2차 배음 6.8% 차이 |
| 안전성 | NaN/Inf/비정규 입력 → 유한 출력 · +6 dBFS 핫 입력 +12 dB → 피크 1.150 (천장 수렴) |

**JUCE 컴파일 검증**: `PluginProcessor.cpp` / `PluginEditor.cpp`를 JUCE 8.0.4 헤더로 Zig Clang 22 `-std=c++20 -O2 -Wall -Wextra -c` 컴파일 → **오류 0 · 경고 0**.
CMakeLists.txt도 CMake 스텁 구성·`JavryGoldDspTest` 빌드까지 검증 완료.

---

## 5. 파일 구성

```
Javry_Gold_Saturator/
├─ CMakeLists.txt                 JUCE 8.0.4 · C++20 · VST3+Standalone · JavryGoldDspTest 옵션
├─ ci/build_windows.ps1           GitHub Actions(Windows)용 빌드·패키징 스크립트 (VS 2019/2022/2026 자동 감지)
├─ build_vst3.bat                 로컬 Windows 더블클릭 빌드 도우미
├─ .github/workflows/build-vst3.yml
├─ Resources/panel_bg.png         골드 1U 전면 패널 실사 배경 (2048×256 RGB, 리터칭 완료)
├─ Source/
│   ├─ JavryGoldDsp.h             핵심 DSP (JUCE 무관, 64-bit double, 테스트와 공유)
│   ├─ PluginProcessor.h / .cpp   APVTS 파라미터 · 레이턴시 보고 · 상태/미터 getter
│   └─ PluginEditor.h / .cpp      1U 골드 에디터 · 37×2 LED 미터 · 상태 LED · 도트매트릭스 LCD · 노브
├─ tests/dsp_test.cpp             수치 검증 스위트 (129개 체크)
└─ README.md
```

워크플로 원본 백업: `drafts/javry-gold-workflow/build-vst3.full.yml` · GitHub 웹용 최소 워크플로: `downloads/Javry_Gold_Saturator_workflow_min.yml`

---

## 6. 빌드 & 설치

- **GitHub Actions**: 저장소에 푸시하면 `windows-latest`에서 자동 빌드 → 아티팩트 `Javry_Gold_Saturator_VST3_Windows_x64`
  (Pickle GitHub App 토큰에는 `workflows` 권한이 없어 `.github/workflows/build-vst3.yml` 첫 커밋은 웹에서 한 번 올려 주셔야 합니다.)
- **로컬 Windows**: `build_vst3.bat` 더블클릭 (CMake 3.22+ & Visual Studio C++ 워크로드 필요, 첫 실행 시 JUCE 8.0.4 다운로드)
- **설치**: 생성된 `Javry Gold Saturator.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사 → DAW에서 VST3 재스캔
- **UI 테스트만**: `cmake -B build -DJAVRY_BUILD_TESTS=ON && cmake --build build --target JavryGoldDspTest`

## 7. 다음 단계 (승인 대기)

1. 재선님께 **UI 프리뷰**(`downloads/javry_gold_saturator_ui_preview_v2.png`) 확인·승인
2. 승인 후 GitHub 저장소 생성·푸시 → Actions 빌드 → `Javry_Gold_Saturator_VST3_Windows_x64.zip` 전달
3. DAW에서 실사용 확인 (노브 0–12 dB, LED 미터, LCD 표기)
