# detecttest.c 설명

detect.c 단독 테스트. 단위 테스트와 실제 패킷 테스트(live) 두 가지가 있다.

## 빌드

```bash
cd tests/detect
make                       # 라즈베리파이용 (aarch64)
make CROSS_COMPILE=        # 현재 PC용 (확인용)
scp detecttest pi@<라즈베리파이IP>:~
```

`detect.c`와 `capture.c`를 함께 컴파일하고, 실제 패킷 테스트의 로그는 실행한 폴더의 `detecttest.log`에 쓴다. 단위 테스트의 로그는 임시 폴더에 쓰고 끝나면 지운다.

## 단위 테스트

```bash
./detecttest
```

네트워크 없이 가짜 패킷을 직접 넣고 시각도 직접 지정해서 판정 규칙을 확인한다. 마지막에 `ALL PASSED`가 나오면 통과.

| 검사 | 확인 내용 |
| --- | --- |
| 19개 / 20개 포트 | 20번째 포트에서 경보, 공격자 IP, 레벨 8 |
| 한 포트 반복 | SYN flood는 스캔이 아님 |
| 느린 스캔 | 5초에 17개밖에 못 채우면 판정하지 않음 |
| 4999ms / 5000ms 경계 | 5초 경계 처리 |
| ACK, SYN-ACK, RST, UDP | SYN이 아니면 무시 |
| IP 두 개 | 포트를 합치지 않음 |
| 경보 흐름 | 한 번만 판정, ack 전까지 유지, ack 후 건수와 IP 유지, 조용해진 뒤 재판정, 스캔 중 재판정 없음, 잠깐 느려져도 같은 스캔 |
| 위협 수준 감소 | 5초 지나면 0 |
| IP 600개 | 표가 가득 차도 이후 스캔을 탐지 |
| 로그 | 한 줄, 형식, 탐지당 한 번만 기록 |

## 실제 패킷 테스트

파이에서 실행하고 다른 컴퓨터에서 스캔을 보낸다. 관리자 권한이 필요하다.

```bash
sudo ./detecttest live eth0
```

| 입력 | 동작 |
| --- | --- |
| Enter | `detect_ack` (경보 확인) |
| Ctrl+C | 종료 |

1초마다 `status level N count N alarm N attacker IP`가 나오고, 탐지되면 `DETECT` 줄이 나온다.

**스캔 보내기 (다른 컴퓨터, 파이의 IP로)**

```bash
nmap -sS -p 1-100 <파이IP>
```

nmap이 없으면 우분투에서:

```bash
for p in $(seq 20000 20030); do (timeout 0.2 bash -c "echo > /dev/tcp/<파이IP>/$p") 2>/dev/null; done
```

정상 출력 예:

```
status level 0 count 0 alarm 0 attacker -
DETECT level 8 count 1 alarm 1 attacker 192.168.0.10
status level 8 count 1 alarm 1 attacker 192.168.0.10
```

Enter를 누르면 `ack   level 0 count 1 alarm 0 attacker 192.168.0.10`처럼 경보만 해제된다.
`detecttest.log`에 탐지 한 줄이 기록된다.

| 증상 | 원인 |
| --- | --- |
| `capture_open: Operation not permitted` | sudo 없이 실행 |
| `capture_open: No such device` | 인터페이스 이름이 다름. `ip link`로 확인 |
| 탐지가 안 됨 | 같은 네트워크인지, 5초 안에 20개 이상 보냈는지 확인 |
