# rotary

Raspberry Pi 4B 로터리 인코더 드라이버

- 담당: 이명건
- 구현: [rotary.c](rotary.c)


## 5핀 배선

| 인코더 핀 | Raspberry Pi 4B 40핀 헤더 | 현재 코드에서의 의미 |
| --- | --- | --- |
| CLK | GPIO23, 물리 핀 16 | HIGH→LOW 인터럽트: 기본값에서 시계 방향 `1` |
| DT | GPIO24, 물리 핀 18 | HIGH→LOW 인터럽트: 기본값에서 반시계 방향 `-1` |
| SW | GPIO25, 물리 핀 22 | HIGH→LOW 인터럽트: 누름 `2` |
| + | 3.3V | 인코더 전원 |
| GND | GND | 접지 |

## 응용 프로그램 인터페이스

공유 헤더 [rotary_event.h](../../include/rotary_event.h)는 드라이버가 반환할
`rotary_event_t`를 **부호 있는 32비트 정수**로 정의한다. `read()` 한 번은
이벤트 한 개, 즉 4바이트를 반환한다.

| 값 | 이름 | 응용 프로그램에서의 해석 |
| ---: | --- | --- |
| `1` | `ROTARY_EVENT_CW` | 시계 방향 회전 |
| `-1` | `ROTARY_EVENT_CCW` | 반시계 방향 회전 |
| `2` | `ROTARY_EVENT_PRESS` | 버튼 누름. 회전량 `+2`가 아님 |

응용 프로그램은 `/dev/rotary`를 `O_RDONLY | O_NONBLOCK`으로 열어
`poll()`의 `POLLIN`을 기다린 다음 `read(fd, &event, sizeof(event))`를
호출한다. 드라이버의 `.poll`은 대기 큐에 호출자를 등록하고, 이벤트 큐에
값이 있으면 읽기 가능을 반환한다. 인터럽트 처리 함수가 이벤트를 넣으면
대기 중인 `poll()`/`read()`를 깨운다. 실제 호출·오류 처리 예시는
[rotarytest.c](../../tests/rotary/rotarytest.c)에 있다.
