# ledbar

LED 8개 위협 수준 게이지 드라이버 (/dev/ledbar)

- 담당: 김현희
- 핀 (BCM): GPIO16 DS, GPIO20 SH_CP, GPIO21 ST_CP
- 파일: ledbar.c, Makefile, include/ledbar_ioctl.h

## 회로

| 연결 | 내용 |
| --- | --- |
| GPIO16 (36번 핀) | 595 DS(14) |
| GPIO20 (38번 핀) | 595 SH_CP(11) |
| GPIO21 (40번 핀) | 595 ST_CP(12) |
| QA(15), QB~QH(1~7) | 220Ω → LED1~LED8 애노드 |
| LED 캐소드 | GND |
| VCC(16), MR(10) | 3.3V |
| GND(8), OE(13) | GND |

## 사용

| 방법 | 동작 |
| --- | --- |
| write 1바이트 | 비트 패턴 표시 (bit0 LED1 ~ bit7 LED8) |
| `LEDBAR_SET_LEVEL` | 게이지 0~8칸 (LED1부터 n개). 9 이상은 -EINVAL |
| `LEDBAR_CLEAR` | 전부 끄기 |

## 빌드

```bash
cd drivers/ledbar
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=<커널 소스>
cd ../../tests/ledbar
make CROSS_COMPILE=aarch64-linux-gnu-
```

## 테스트

```bash
sudo insmod ledbar.ko
sudo ./ledbartest <명령>
```

| 명령 | 확인 내용 | 결과 |
| --- | --- | --- |
| `255` | LED·저항 배선 | 8개 모두 켜짐 |
| `walk` | 출력 핀 순서 | LED1 → LED8 한 칸씩 이동 |
| `level 5` | 게이지 ioctl | LED1~5 켜짐 |
| `sweep` | 연속 갱신 | 0 → 8 → 0칸 3회 반복 |
| `129` | 비트 패턴 write | LED1, LED8만 켜짐 |
| `clear` | 끄기 | 전부 꺼짐 |
| `bad` | 잘못된 입력 거부 | 레벨 9, 모르는 ioctl 모두 실패 |

![ledbar 테스트](ledbar_test.jpg)
