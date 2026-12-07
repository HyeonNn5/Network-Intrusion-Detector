# fnd

7세그먼트 2자리 드라이버 (/dev/fnd)

- 담당: 김현희
- 핀 (BCM): GPIO17 DS, GPIO27 SH_CP, GPIO18 ST_CP
- 파일: fnd.c, Makefile, include/fnd_ioctl.h

## 회로

74HC595 두 개를 체인으로 연결

| 연결 | 내용 |
| --- | --- |
| GPIO17 (11번 핀) | 595 #1 DS(14) |
| GPIO27 (13번 핀) | 두 칩 SH_CP(11) |
| GPIO18 (12번 핀) | 두 칩 ST_CP(12) |
| 595 #1 Q7'(9) | 595 #2 DS(14) |
| 595 #1 QA~QH | 220Ω → 왼쪽 표시기(십의 자리) A~G, DP |
| 595 #2 QA~QH | 220Ω → 오른쪽 표시기(일의 자리) A~G, DP |
| VCC(16), MR(10) | 3.3V |
| GND(8), OE(13) | GND |
| 표시기 COM(3, 8) | GND (공통 캐소드) |

## 사용

| 방법 | 동작 |
| --- | --- |
| write 1바이트 0~99 | 두 자리 숫자 표시, 10 미만은 십의 자리 끔. 100 이상은 -EINVAL |
| `FND_CLEAR` | 전부 끄기 |
| `FND_ALL_ON` | 모든 세그먼트 켜기 |
| `FND_SET_RAW` | 세그먼트 값 직접 지정. 상위 8비트 십의 자리, 하위 8비트 일의 자리 |

세그먼트 비트: bit0 A ~ bit6 G, bit7 DP

## 빌드

```bash
cd drivers/fnd
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=<커널 소스>
cd ../../tests/fnd
make CROSS_COMPILE=aarch64-linux-gnu-
```

## 테스트

```bash
sudo insmod fnd.ko
sudo ./fndtest <명령>
```

| 명령 | 확인 내용 | 결과 |
| --- | --- | --- |
| `all` | 전체 세그먼트 배선 | 두 자리 모두 8. |
| `seg` | QA~QH와 세그먼트 연결 순서 | A → B → … → DP 순서로 하나씩 켜짐 |
| `42` | 자리 순서 | 42 |
| `count` | 연속 갱신 | 0~99 차례로 표시 |
| `raw 4040` | ioctl 직접 지정 | -- |
| `clear` | 끄기 | 전부 꺼짐 |
| `bad` | 잘못된 입력 거부 | 100, 모르는 ioctl 모두 실패 |

![fnd 테스트](fnd_test.jpg)
