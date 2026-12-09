# dotmatrixtest.c 설명

/dev/dotmatrix 단독 테스트 프로그램.

## 빌드와 실행

```bash
cd tests/dotmatrix
make                                  # 우분투 PC
scp dotmatrixtest <사용자>@<파이IP>:~

sudo insmod dotmatrix.ko              # 파이
sudo ./dotmatrixtest <명령>
```

## 명령

| 명령 | 확인 내용 | 정상 결과 |
| --- | --- | --- |
| `dot` | 극성, 기준 위치 | 왼쪽 위 점 하나 |
| `row` | 행 배선 순서 | 가로줄이 위에서 아래로 이동 |
| `col` | 열 배선 순서 | 세로줄이 왼쪽에서 오른쪽으로 이동 |
| `all` | 빠진 LED, 깜빡임 | 64개 모두 켜짐 |
| `f` | 좌우·상하 반전 | 글자 F |
| `warn` | 경고 아이콘 | 삼각형 안에 느낌표 |
| `graph` | 막대그래프 ioctl | 산 모양 그래프가 왼쪽으로 흐름 |
| `clear` | 끄기 | 전부 꺼짐 |
| `bad` | 잘못된 입력 거부 | PASS 3줄 |

## 함수

| 함수 | 역할 |
| --- | --- |
| `show` | 8바이트 한 화면 write |
| `command` | ioctl 호출과 에러 출력 |
| `test_*` | 명령별 화면 구성 |
| `expect_error` | 기대한 errno로 실패했는지 판정 |

화면 데이터는 바이트 하나가 한 행이고 bit0이 왼쪽(C1)이다.
`-static`으로 빌드해 파이의 라이브러리 버전에 영향받지 않는다.

## 명령별 출력

| 명령 | 터미널 출력 | 걸리는 시간 |
| --- | --- | --- |
| `row` | R1 ~ R8 | 약 5초 |
| `col` | C1 ~ C8 | 약 5초 |
| `graph` | 없음 | 약 10초 |
| 그 외 | 없음 (`bad` 제외) | 즉시 |

`bad` 정상 출력

```
PASS write 1 byte: Invalid argument
PASS bar level 9: Invalid argument
PASS unknown ioctl: Inappropriate ioctl for device
```

| 에러 | 원인 |
| --- | --- |
| `Permission denied` | sudo 없이 실행 |
| `No such file or directory` | 모듈을 올리지 않음 |
