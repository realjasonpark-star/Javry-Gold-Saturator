# Javry Gold Saturator (VST3)

> **Master Analog Saturation** · Discrete Class-A + Transformer Flux + Javry Gold 6-Harmonic Soft Saturation
> 8x half-band FIR oversampling · ISO 226 equal-loudness auto-gain · 2U (2:1) brushed-gold rack UI
> Windows x64 VST3 / Standalone · JUCE 8.0.4 · C++20

재선님의 VST3 플러그인 **Javry Gold Saturator** (8차: 2U 와이드 UI · 리사이즈 · 7차 시그니처 UI)입니다.
Lavry Gold AD122-96 MX **2U 랙 전면 패널**을 오마주한 **브러시드 아노다이징 골드** 패널에,
왼쪽에 드로잉 초상화 스케치, 가운데 **SATURATION 노브 단 1개(0.0 ~ +12.0 dB)**, 위쪽에 **30단계 듀얼 LED 레벨 미터(LEFT/RIGHT)**,
왼쪽 아래에 **상태 LED 6개**와 **녹색 백라이트 도트매트릭스 LCD**를 배치했습니다.
DSP는 64-bit `double` 회로 수식 모델 + 8x 오버샘플링 + H2~H6 6차 배음 소프트 새추레이션 + ISO 226 등청감 보정 오토 게인으로 설계했습니다.

---

## 1. 한눈에 보기

| 항목 | 내용 |
|---|---|
| 제품명 | **Javry Gold Saturator** |
| 제조사 / 브랜드 | `JasonPark Audio` / `Javry Audio` |
| 플러그인 코드 | `Jgsa` (제조사 코드 `Jprk`, `com.jasonparkaudio.javrygoldsaturator`) |
| 포맷 | VST3 / Standalone (Windows x64), Stereo In/Out (Mono In/Out 지원) |
| 버전 | 1.0.0 (8차 개정: 2U 2:1 리사이즈 UI · 6차 6-harmonic saturation · fast LED ballistics) |
| 컨트롤 | **SATURATION 노브 1개** (`saturationDb`, 0.0 ~ +12.0 dB, 0.1 dB 스텝, 기본 0.0) |
| 내부 처리 | **64-bit `double`** 전 구간 · 8x/4x/2x/1x 자동 오버샘플링 (내부 레이트 항상 ~352.8–384 kHz) |
| 레이턴시 | 8x: **224 샘플** (44.1k 5.08 ms / 48k 4.67 ms) · 4x: 192 (2.18 / 2.00 ms) · 2x: 128 (0.73 / 0.67 ms) · 1x: 0 |
| 안티에일리어싱 | 하프밴드 FIR 257탭 · Kaiser β=10.5 · 스톱밴드 ≤ −107.5 dB · 측정 폴드백 억제 **102.8–121.0 dB** |
| 검증 | C++ DSP 테스트 **151 / 151 통과** (Zig Clang 22, JUCE 헤더 컴파일 오류 0 · 경고 0) |
| 상태 | 8차(2U 2:1 UI · 리사이즈) 개정 완료 · GitHub `main` 푸시 → Actions Windows VST3 빌드 |

---

## 2. UI 구성 (디자인 그리드 1408 × 704 = 2:1, 실사 골드 2U 전면 패널 사진 기반)

배경(`Resources/panel_bg.png`, 1408×704 RGB)은 **2U 골드 전면 패널 사진**을 원본 해상도 그대로 리터칭한 것입니다.
브러시드 골드 질감·랙 이어/장착 슬롯·육각 나사·왼쪽 드로잉 초상화 스케치·
`Master Analog Saturation` 필기체·`FEEL / GHOOD / MUSIC.` 로고·`JasonPark` 스크립트 로고·인쇄 문구는 그대로 살리고,
**실시간 요소 자리만 비워** 두었습니다 —
꺼진 LED 홈 30×2 + 상태 LED 6개, 깨끗한 녹색 백라이트 LCD, 포인터 없는 블랙 메탈 노브 캡.
모든 드로잉·히트테스트는 논리 좌표(1408×704)로 하고 하나의 `AffineTransform` 스케일로 그려서,
어떤 창 크기에서도 1픽셀 어긋남 없이 또렷합니다. 창은 **기본 704×352(디자인 그리드의 50%)**, **2.0 고정 비율**,
리사이즈 범위 **480×240 ~ 2112×1056** (`setResizable(true, true)` · `setFixedAspectRatio(2.0)`).
사진 리터칭 내역(8차 2U UI): 두 줄의 켜진 LED 돔(좌 24개·우 22개)을 사진의 꺼진 돔으로 복원,
상태 LED `48/96`·`LOCK`·`20+` 소등, LCD 도트 문자 제거, 노브 화이트 포인터 제거,
노브의 잘못된 `+2`/`+8` 라벨 제거(다이얼은 `0 / +3 / +6 / +9 / +12`), 오른쪽 아래 별 워터마크 제거.
LED 눈금(`-∞, -55, -50, -45, -25, -24, -23, -22, -21, … -1, 0`)은 원본 그대로 유지했습니다.
모든 실시간 좌표를 새 사진에서 실측해 0.5 px 이내로 재매칭했습니다
(LED 그리드 x0 507.0 · 피치 29.664 · 행 y 121.5 / 228.6, 상태 LED x 270.9 · y 429.25~621.75, LCD 395.8~928.8 × 466.6~581.4, 노브 중심 1150.5 / 551.5).

### 왼쪽 — 듀얼 LED 레벨 미터 (LEFT / RIGHT)
- 사진과 동일한 30단계 눈금: `-∞, -55, -50, -45, -25, -24, -23, -22, -21, … -2, -1, 0`
  (초록 `-∞ ~ -11` · 노랑 `-10 ~ -7` · 빨강 `-6 ~ 0 dBFS`)
- `0 dBFS = 0.00 dB` 기준 (실효 피크 보간으로 ±0.05 dB 정확도)
- **빠른 아날로그 피크 LED 발라스틱스 (6차 개선)**
  - **어택**: τ 0.3 ms (10–90 % 약 0.7 ms, −1 dB 도달 1.33 ms) — 사실상 즉각
  - **릴리스**: 111.1 dB/s · **20 dB 하강 180 ms** (기존 20 dB/s = 1.0 s 대비 5.5배 빠름)
  - **피크 홀드**: 0.75 s 유지 후 같은 빠른 속도로 하강 (기존 1.5 s → 0.75 s)
  - **잔광**: 18 ms (기존 85 ms) · **UI 타이머 60 Hz** (기존 30 Hz)
  - 오디오 스레드 → UI: 락프리 `std::atomic` (acquire/release) + **CAS max transient latch**
    (`takeTransientPeakDb()`가 `atomic exchange`로 읽고 비움) → UI 틱 사이의 1샘플 피크도 누락 없음
- 왼쪽 `GAIN` 트림 포인트 2개와 `LEFT`/`RIGHT` 브래킷은 사진과 같은 장식 인쇄

### 왼쪽 아래 — 상태 LED 컬럼 (6개)
| LED | 점등 조건 |
|---|---|
| **44/88** | 호스트 샘플레이트가 44.1 / 88.2 kHz |
| **48/96** | 그 외 (48 / 96 kHz 및 176.4 / 192 / 352.8 / 384 kHz = "48/96+") |
| **EXT** | 비표준(가변) 외부 클럭 샘플레이트 감지 시 |
| **LOCK** | 내부 오버샘플링 필터 락 (DSP 준비 완료) |
| **20+** | 새추레이션 활성 (SATURATION > 0 dB) |
| **MAX** | 출력 피크가 0 dBFS 부근(−0.3 dBFS 이상)에 도달 |

### 가운데 아래 — 녹색 백라이트 LCD (도트매트릭스 5×7 폰트 내장)
- **1행 (큼)**: `SAT: +3.5 dB` — 노브 값 즉시 반영 (0.0 ~ +12.0 dB, 0.1 단위)
- **2행**: `48.0kHz 8xOS 64BIT EQ-L` — 실제 호스트 샘플레이트 · 오버샘플링 배수 · 64-bit 내부 연산 · EQ-L(ISO 226 등청감 오토 게인)

### 오른쪽 — 단일 SATURATION 노브
- 실사 사진의 노브 베젤 위에 **정밀 로터리 노브 1개** (`SATURATION`, 0.0 ~ +12.0 dB)
- 스케일: 사진 눈금 13개를 노브 상면 중심(1150.5, 551.5) 기준으로 실측 — 0 dB 135.9°(왼쪽 아래) → +6 dB 260.7°(위) → +12 dB 419.7°(오른쪽 아래),
  라벨 `0 / +3 / +6 / +9 / +12`. 사진 속 노브가 살짝 비스듬히 찍혀 눈금 간격이 균일하지 않아,
  각 dB 값을 자기 인쇄 눈금 방향에 그대로 매핑합니다(13점 구간별 선형 보간) → 어떤 값에서도 포인터가 정확히 그 눈금을 가리킵니다
- 아이보리 포인터(r 23 → 57 px, 폭 5 px): 노브 바디(배경 사진) 위에 값 각도로만 회전. **호버 시 절대 흔들리지 않음**
- 조작: 세로/가로 드래그, **마우스 휠**, **더블클릭 → 0.0 dB 리셋**

---

## 3. DSP 설계 (White-box 회로 수식 모델 + 6차 배음 + 등청감)

신호 경로 (`Source/JavryGoldDsp.h`, 전 구간 `double`):

1. **오버샘플링 (Linear-Phase Half-band FIR, 257탭, Kaiser β=10.5, 컷오프 0.25 cyc)**
   - 호스트 44.1 / 48 kHz → **8x** (352.8 / 384 kHz) · 88.2 / 96 kHz → **4x** · 176.4 / 192 kHz → **2x** · 352.8 / 384 kHz → **1x**
   - 통과대역 리플 0.00003 dB (0–0.227 cyc), 0.273 cyc 이상 스톱밴드 **−107.5 dB**
   - 업/다운 각 단이 64/32/16 호스트 샘플 지연 → 총 레이턴시 **224 / 192 / 128 / 0 샘플**, `setLatencySamples()`로 정확히 보고
2. **드라이브 게인 (6차 재설계)** — 오목한 음악적 드라이브 커브
   - `x = SATURATION / 12 (0..1)`, `G = 1 + 8.009·x − 3.828·x²` + 채널 게인 공차 ±0.03 dB
   - `0 dB → ×1.00`, `+3 → ×2.76`, `+6 → ×4.05`, `+9 → ×4.85`, `+12 → ×5.18`
   - 0 dB에서는 0 dBFS 입력도 니( knee) 시작에 살짝 닿는 정도로 투명, +9~+12 dB에서 완전하고 풍성한 포화
3. **프리엠퍼시스 / 디엠퍼시스 (정확한 대수적 역필터 쌍)**
   - LOW SHELF **+1.2 dB @ 150 Hz** · BELL **+2.0 dB @ 3.2 kHz (Q 0.9)** · HIGH SHELF **+2.5 dB @ 6.5 kHz**
   - 코어 뒤의 디엠퍼시스가 정확한 역전달함수 → **소신호는 전 주파수 0.000 dB**
   - 1 kHz 기준 배음 틸트: H2 −1.1 dB · H3 −2.1 dB · H4 −2.2 dB · H5 −2.0 dB · H6 −1.8 dB →
     2~6 kHz의 H4~H6이 쏘지 않고 실키하고 따뜻하게 들림
4. **Discrete Class-A 입력단 (비대칭 트랜스컨덕턴스)**
   - `y = (tanh(a·x + b) − tanh(b)) · cosh²(b)/a`, `a = 0.09`, `b = 0.020` (채널별 ±3% 바이어스 공차)
   - 0 dB에서도 짝수(2차) 중심의 미세한 따뜻함(THD 0.045 % @ −6 dBFS), 드라이브와 함께 매끄럽게 증가
5. **Transformer Core / Magnetic Flux 모델**
   - `φ(s) = x(s)/(s + ωc)` (ωc = 2π·2.5 Hz 누설 적분기) → 100 Hz 기준 자속 정규화 `φₙ = 40·φ`
   - `y = x − kF · φₙ³ / (1 + (φₙ/φs)²)`, `kF = 0.001`, `φs = 2.5`
   - 저역으로 갈수록 자속이 커져 **저역이 단단하게 눌리고(밀도)** 고역은 맑게 유지
6. **Javry Gold 6-Harmonic Soft Saturation (C² 이상 연속, 6차 개정 핵심)**
   - 비대칭(짝수 배음 H2·H4·H6) + 대칭 소프트 클리핑(홀수 배음 H3·H5)을 겸비한 **양방향 스무드 니 리미터**:
     ```
     한쪽(side):  y = x                              (x ≤ t, 선형 구간)
                  y = t + w·(u − u⁶ + 3u⁵ − 2.5u⁴)    (t < x < t+w, u = (x−t)/w, w = 2(C−t))
                  y = C                              (x ≥ t+w, 천장)
     ```
     - `+` 반(side): knee start **t₊ = 1.0343**, ceiling **C₊ = 1.8518** → 짝수 배음(H2 우세) 담당
     - `−` 반(side): knee start **t₋ = 1.8842**, ceiling **C₋ = 2.5613** → 홀수 배음(H3·H5) 담당
     - 미분(기울기) `1 − (6u⁵ − 15u⁴ + 10u³)`이 니 양 끝에서 값·기울기·곡률·저크까지 연속(**C³**,
       요구 조건 C² 이상 충족), 유계(≤ C)·단조 증가 — 하드 클리핑 전혀 없음
     - 채널별 천장 공차 ±0.8 % (스테레오 미세 오차)
   - 1 kHz 사인파에서 **H2 > H3 > H4 > H5 > H6** 로 부드럽게 테이퍼링, 7차 이상(H7·H8)은 H6 아래로 억제
   - 0 dB: THD 0.045 %(투명) · +6 dB: THD 3.84 %(따뜻한 밀도) · +9 dB: 7.51 % · +12 dB: 8.89 %(풍성한 포화)
   - 8x 오버샘플링이 고차 배음 에일리어싱을 추가로 제거(15 kHz 15k+drive 폴드백 ≤ −119.6 dBc)
7. **2.5 Hz 1차 DC 블로커 (TPT 하이패스)** — 비대칭 회로의 DC 성분 제거
8. **ISO 226:2003 등청감 보정 오토 게인 (Equal-Loudness Matched Auto-Gain)**
   - ISO 226 60/70/80 phon 평균 감도 곡선(1 kHz = 0 dB, 20 Hz–10 kHz)을 **6단 RBJ 필터**로 구현
     (29개 1/3 옥타브 밴드 기준 rms **0.40 dB** @44.1/48k, 최대 0.81 dB)
   - 드라이브의 정적 1/G 보상 + ISO 226 가중 음량을 건조 입력과 맞추는 느린 서보 (τ 0.30 s)
   - 노브를 0→+12 dB로 올려도 **지각 음량이 일정** (100 Hz / 1 kHz / 4 kHz / 8 kHz × 0/3/6/9/12 dB 편차 **+0.03~+0.04 dB**, 기준 ±0.3 dB)
9. **스테레오 컴포넌트 오차 (Stereo Tolerance)**
   - L/R 게인 **+0.03 / −0.03 dB**, 바이어스 ±3%, 코어 ±0.6%, 새추레이션 천장 ±0.8% — 미세한 입체감
10. **호스트 레이트 소프트 출력 천장 (C²)** — |x| ≤ 1.0 완전 투명, 0 dBFS 초과분은 점근 1.15로 매끄럽게 수렴 (하드 클리핑 0건)
11. **LED 피크 미터 발라스틱스 (6차 재설계)**
    - 어택 τ 0.3 ms · 릴리스 111.1 dB/s(20 dB / 180 ms) · 피크 홀드 0.75 s 후 같은 속도로 하강
    - 실효 피크(포물선 크레스트 보간) + 바닥 −120 dBFS · 락프리 atomic + CAS max transient latch(exchange)

**실시간 안전성**: `processBlock` 내 메모리 할당 0 · 락 0 (prepare에서 모든 버퍼 선할당) · `ScopedNoDenormals` · NaN/Inf 입력 방어 · 파라미터 20 ms 스무딩.

**CPU 부하** (Zig Clang -O2, 싱글코어, 5초 스테레오 노이즈 기준): 44.1k 10.5–11.3% · 48k 11.8–11.9% · 96k 10.4–10.6%.

---

## 4. 수치 검증 결과 (`tests/dsp_test.cpp`, **151 / 151 통과**)

```
zig c++ -std=c++20 -O2 -I Source tests/dsp_test.cpp -o JavryGoldDspTest && ./JavryGoldDspTest
```

### 1 kHz @ −6 dBFS 드라이브 스윕 — THD % 및 H2~H6 dBc (기준 = 1 kHz 펀더멘털)

| SAT | THD % | H2 | H3 | H4 | H5 | H6 | H7 / H8 (%) | peak |
|---|---|---|---|---|---|---|---|---|
| +0 dB | **0.0454** | −67.34 dBc (0.043 %) | −76.68 dBc (0.015 %) | −137.15 dBc | −148.32 dBc | −167.16 dBc | 0.000 / 0.000 | 0.503 |
| +3 dB | **0.3323** | −52.44 dBc (0.239 %) | −53.78 dBc (0.205 %) | −62.53 dBc (0.075 %) | −64.72 dBc (0.058 %) | −67.67 dBc (0.041 %) | 0.026 / 0.014 | 0.502 |
| +6 dB | **3.8422** | −30.59 dBc (2.956 %) | −33.60 dBc (2.089 %) | −38.97 dBc (1.126 %) | −44.57 dBc (0.591 %) | −55.04 dBc (0.177 %) | 0.016 / 0.090 | 0.509 |
| +9 dB | **7.5113** | −24.86 dBc (5.715 %) | −26.87 dBc (4.533 %) | −36.72 dBc (1.458 %) | −40.65 dBc (0.928 %) | −49.46 dBc (0.336 %) | 0.160 / 0.293 | 0.507 |
| +12 dB | **8.8867** | −23.78 dBc (6.473 %) | −24.70 dBc (5.823 %) | −38.38 dBc (1.205 %) | −39.71 dBc (1.034 %) | −43.07 dBc (0.702 %) | 0.248 / 0.305 | 0.502 |

- THD·H2·H3 모두 드라이브에 대해 단조 증가
- +6 / +9 / +12 dB 모두 **H2 > H3 > H4 > H5 > H6** 테이퍼링, H6 뚜렷이 존재, H7·H8 < H6
- +0 dB THD 0.045 % (투명 + 미세한 2차 따뜻함 H2 > H3) · +6 dB 3.84 % · +12 dB 8.89 % (모두 목표 범위)
- 0 dBFS @ +12 dB: THD 21.78 % (H2 5.08 %, H3 19.90 %), peak **0.8448** (소프트 천장 수렴, 하드 클립 0)

### 나머지 항목

| 항목 | 결과 |
|---|---|
| 하프밴드 FIR 설계 | DC 이득 1.000000, 대칭 오차 0, 통과대역 리플 0.00003 dB, 0.25 cyc −6.02 dB, 스톱밴드 **−107.5 dB** |
| 오버샘플링 · 레이턴시 | 44.1k/48k 8x → 224 샘플 · 88.2k/96k 4x → 192 · 176.4k/192k 2x → 128 · 352.8k/384k 1x → 0, **임펄스 피크 위치 = 보고 레이턴시 정확히 일치** |
| 0 dB 투명성 (48k) | 주파수 응답 20 Hz–20 kHz **+0.030 dB 평탄** (L 채널 공차) · 1 kHz THD: −6 dBFS **0.0454 %** · −3 dBFS **0.0674 %** · 0 dBFS **0.1038 %** (모두 ≤ 0.15 %) |
| 에일리어싱 억제 (15 kHz + 드라이브) | 44.1k +6/+12 dB: 폴드백 3차 **−139.5 / −135.6 dBc** (OS 없음 대비 **118.4 / 121.0 dB** 억제) · 48k: **−140.5 / −119.6 dBc** (117.2 / 102.8 dB 억제) |
| ISO 226 가중 필터 | 1 kHz = 0.000 dB · rms **0.40 dB** @44.1/48k (최대 0.81 dB) · rms 0.61 dB @96k |
| 등청감 오토 게인 | 100 Hz / 1 kHz / 4 kHz / 8 kHz × 0/3/6/9/12 dB 가중 음량 편차 **+0.03~+0.04 dB** (기준 ±0.3 dB) |
| DC 블로킹 (2.5 Hz) | DC 0.25 입력 1초 후 평균 **2.8e−7** · +12 dB 비대칭 포화 후 DC 오프셋 **6.4e−10** |
| LED 미터 교정 | 0 dBFS → 레벨 **+0.032 dB** · 피크 홀드 **+0.043 dB** · −20 dBFS → **−19.97 dB** · 세그먼트 36 점등 |
| LED 어택 / 릴리스 | 어택 **1.33 ms** (0 dBFS 스텝 → −1 dB, 4.67 ms OS 레이턴시 보정 후; τ 0.3 ms = 10–90 % ~0.7 ms) · 릴리스 **20 dB 하강 186 ms** |
| LED 피크 홀드 | 0.5 s 무음에서도 홀드 유지(+0.04 dB) · 0.75 s 경과 후 0.9 s 시점 −16.07 dB로 빠른 하강 |
| 피크 누락 방지 latch | 1샘플 스파이크(0.89) → 53 ms 뒤 `takeTransientPeakDb()` **−1.09 dBFS** 반환, 다음 호출은 −120.0 dB (atomic exchange 초기화) |
| 스테레오 공차 | L−R = **+0.060 dB** (+0.03/−0.03) · 채널별 2차 배음 3.9 % 차이 |
| 안전성 | NaN/Inf/비정규 입력 → 유한 출력 · +6 dBFS 핫 입력 +12 dB → 피크 1.150 (천장 수렴) |

**JUCE 컴파일 검증**: `PluginProcessor.cpp` / `PluginEditor.cpp`를 JUCE 8.0.4 헤더로 Zig Clang 22 `-std=c++20 -O2 -Wall -Wextra -c` 컴파일 → **오류 0 · 경고 0**.
CMakeLists.txt도 CMake 스텁 구성·`JavryGoldDspTest` 빌드까지 검증 완료.

**UI 프리뷰**: `downloads/javry_gold_2u_preview.png` (1408×704, 2U 디자인 그리드 1:1).

---

## 5. 파일 구성

```
Javry_Gold_Saturator/
├─ CMakeLists.txt                 JUCE 8.0.4 · C++20 · VST3+Standalone · JavryGoldDspTest 옵션
├─ ci/build_windows.ps1           GitHub Actions(Windows)용 빌드·패키징 스크립트 (VS 2019/2022/2026 자동 감지)
├─ build_vst3.bat                 로컬 Windows 더블클릭 빌드 도우미
├─ .github/workflows/build-vst3.yml
├─ Resources/panel_bg.png         2U 골드 전면 패널 배경 (1408×704 RGB, 8차 리터칭 완료)
├─ Source/
│   ├─ JavryGoldDsp.h             핵심 DSP (JUCE 무관, 64-bit double, 테스트와 공유)
│   ├─ PluginProcessor.h / .cpp   APVTS 파라미터 · 레이턴시 보고 · 상태/미터 getter
│   └─ PluginEditor.h / .cpp      2U(2:1) 리사이즈 에디터 · 30×2 LED 미터(60 Hz) · 상태 LED · 도트매트릭스 LCD · 노브
├─ tests/dsp_test.cpp             수치 검증 스위트 (151개 체크)
└─ README.md
```

워크플로 원본 백업: `drafts/javry-gold-workflow/build-vst3.full.yml` · GitHub 웹용 최소 워크플로: `downloads/Javry_Gold_Saturator_workflow_min.yml`

---

## 6. 빌드 & 설치

- **GitHub Actions**: 저장소에 푸시하면 `windows-latest`에서 자동 빌드 → 아티팩트 `Javry_Gold_Saturator_VST3_Windows_x64`
  (Pickle GitHub App 토큰에는 `workflows` 권한이 없어 `.github/workflows/build-vst3.yml`은 웹에서 올린 커밋을 유지합니다.)
- **로컬 Windows**: `build_vst3.bat` 더블클릭 (CMake 3.22+ & Visual Studio C++ 워크로드 필요, 첫 실행 시 JUCE 8.0.4 다운로드)
- **설치**: 생성된 `Javry Gold Saturator.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사 → DAW에서 VST3 재스캔
- **UI 테스트만**: `cmake -B build -DJAVRY_BUILD_TESTS=ON && cmake --build build --target JavryGoldDspTest`

## 7. 다음 단계

1. 재선님께 6차 빌드(Windows x64 zip) 전달 → DAW에서 포화감·H2~H6 배음·LED 반응·문구 확인
2. 피드백이 있으면 7차 조정
