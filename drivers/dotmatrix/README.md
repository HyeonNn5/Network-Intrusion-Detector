# dotmatrix

8x8 도트 매트릭스 드라이버 (/dev/dotmatrix)

- 담당: 전현준
- 핀 (BCM): GPIO5 DS, GPIO6 SH_CP, GPIO13 ST_CP
- 파일: dotmatrix.c, Makefile, include/dotmatrix_ioctl.h
- 코드 설명: [dotmatrix.md](dotmatrix.md), [dotmatrix_ioctl.md](../../include/dotmatrix_ioctl.md)

## 회로

74HC595 두 개 체인. U1은 열, U2는 행.

| 연결 | 내용 |
| --- | --- |
| GPIO5 (29번 핀) | U1 DS(14) |
| GPIO6 (31번 핀) | U1, U2 SH_CP(11) |
| GPIO13 (33번 핀) | U1, U2 ST_CP(12) |
| U1 Q7'(9) | U2 DS(14) |
| VCC(16), MR(10) | 3.3V |
| GND(8), OE(13) | GND |

| 595 출력 (핀) | U1 → 저항 → 매트릭스 핀 | U2 → 매트릭스 핀 |
| --- | --- | --- |
| Q0 (15) | 13 (C1) | 9 (R1) |
| Q1 (1) | 3 (C2) | 14 (R2) |
| Q2 (2) | 4 (C3) | 8 (R3) |
| Q3 (3) | 10 (C4) | 12 (R4) |
| Q4 (4) | 6 (C5) | 1 (R5) |
| Q5 (5) | 11 (C6) | 7 (R6) |
| Q6 (6) | 15 (C7) | 2 (R7) |
| Q7 (7) | 16 (C8) | 5 (R8) |

- 저항 8개는 U1(열) 쪽에만 연결 (회로도 기준 220Ω)
- 매트릭스 1088BS: 행이 애노드, 열이 캐소드

## 빌드 (개별 리눅스 PC)

필요한 것: aarch64 크로스 컴파일러, 라즈베리파이에서 실행 중인 것과 같은 버전의 커널 소스(설정·빌드 완료 상태).
라즈베리파이가 64비트인지는 `uname -m`이 `aarch64`인지로 확인.

```bash
cd drivers/dotmatrix
make KDIR=<커널 소스 경로>
```

Makefile 기본값: `KDIR=$HOME/linux`, `ARCH=arm64`, `CROSS_COMPILE=aarch64-linux-gnu-`

## 전송

```bash
modinfo dotmatrix.ko | grep vermagic     # 라즈베리파이 uname -r 과 비교
scp dotmatrix.ko pi@<라즈베리파이IP>:~
```

## 로드

```bash
sudo insmod dotmatrix.ko                  # 1088BS (사용 부품, 기본값)
sudo insmod dotmatrix.ko common_anode=0   # 1088AS
ls -l /dev/dotmatrix
dmesg | tail -3
sudo rmmod dotmatrix
```

## 테스터 없이 확인

```bash
# 왼쪽 위 점 하나
printf '\x01\x00\x00\x00\x00\x00\x00\x00' | sudo tee /dev/dotmatrix >/dev/null
# 윗줄 전체
printf '\xff\x00\x00\x00\x00\x00\x00\x00' | sudo tee /dev/dotmatrix >/dev/null
# 왼쪽 세로줄 전체
printf '\x01\x01\x01\x01\x01\x01\x01\x01' | sudo tee /dev/dotmatrix >/dev/null
```

## 사용

| 방법 | 동작 |
| --- | --- |
| write 8바이트 | 한 화면 표시. 바이트 0~7 = R1~R8, bit0~bit7 = C1~C8 |
| `DOTMATRIX_CLEAR` | 전부 끄기 |
| `DOTMATRIX_ALL_ON` | 전부 켜기 |
| `DOTMATRIX_WARNING` | 경고 아이콘 |
| `DOTMATRIX_PUSH_BAR` | 그래프를 왼쪽으로 한 칸 밀고 오른쪽에 높이 0~8 막대 추가 |

8바이트가 아닌 write, 9 이상의 막대 높이는 -EINVAL. 모르는 ioctl은 -ENOTTY.

## 테스트

```bash
sudo insmod dotmatrix.ko
sudo ./dotmatrixtest <명령>
```

빨간 확장 보드(파이 쪽)가 왼쪽에 오는 방향에서 본 기준. 코드 설명은 [dotmatrixtest.md](../../tests/dotmatrix/dotmatrixtest.md).

| 명령 | 확인 내용 | 결과 |
| --- | --- | --- |
| `dot` | 극성, 기준 위치 | 왼쪽 위 점 하나 |
| `row` | 행 배선 순서 | 가로줄이 위에서 아래로 이동 |
| `col` | 열 배선 순서 | 세로줄이 왼쪽에서 오른쪽으로 이동 |
| `f` | 좌우·상하 반전 | 글자 F |
| `all` | 빠진 LED, 깜빡임 | 미확인 |
| `warn` | 경고 아이콘 | 미확인 |
| `graph` | 막대그래프 ioctl | 미확인 |
| `clear` | 끄기 | 미확인 |
| `bad` | 잘못된 입력 거부 | 미확인 |

## 문제 해결 기록

| 증상 | 원인 | 해결 |
| --- | --- | --- |
| `dot`에서 대각선만 꺼지고 `all`은 안 켜짐 | GPIO6(SH_CP)과 GPIO13(ST_CP)이 바뀜 | 두 선 교체 |
| 켜짐과 꺼짐이 반대 | 1088BS를 AS 극성으로 구동 | `common_anode=1` (현재 기본값) |
