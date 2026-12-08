# dotmatrix_ioctl.h 설명

드라이버와 응용 프로그램이 함께 쓰는 ioctl 번호 정의.

매직 넘버는 0xC2 (fnd 0xC0, ledbar 0xC1 다음).

| 명령 | 번호 | 인자 | 동작 |
| --- | --- | --- | --- |
| `DOTMATRIX_CLEAR` | 0 | 없음 | 전부 끄기 |
| `DOTMATRIX_ALL_ON` | 1 | 없음 | 전부 켜기 |
| `DOTMATRIX_WARNING` | 2 | 없음 | 경고 아이콘 |
| `DOTMATRIX_PUSH_BAR` | 3 | 높이 0~8 (값 그대로) | 트래픽 그래프에 막대 추가 |

| 상수 | 값 |
| --- | --- |
| `DOTMATRIX_ROWS` | 8 (write 길이) |
| `DOTMATRIX_MAX_LEVEL` | 8 |

## 사용 예

```c
int fd = open("/dev/dotmatrix", O_WRONLY);
ioctl(fd, DOTMATRIX_PUSH_BAR, 5);
ioctl(fd, DOTMATRIX_WARNING);
```

## 입력값과 반환값
| 호출 | 결과 | errno / 메시지 |
| --- | --- | --- |
| write 8바이트 | 8 | 화면 변경 |
| write 0~7 또는 9바이트 이상 | -1 | EINVAL, Invalid argument |
| write 잘못된 주소 | -1 | EFAULT, Bad address |
| `PUSH_BAR` 0~8 | 0 | 막대 추가 |
| `PUSH_BAR` 9 이상 | -1 | EINVAL, Invalid argument |
| 정의에 없는 ioctl | -1 | ENOTTY, Inappropriate ioctl for device |

| ioctl | 실제 숫자 |
| --- | --- |
| `DOTMATRIX_CLEAR` | 0x0000C200 |
| `DOTMATRIX_ALL_ON` | 0x0000C201 |
| `DOTMATRIX_WARNING` | 0x0000C202 |
| `DOTMATRIX_PUSH_BAR` | 0x0000C203 |

0xC2는 매직 번호, 마지막 바이트는 명령 번호다.
