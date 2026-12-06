# Network Intrusion Detector

라즈베리파이 4가 네트워크에 연결된 감시 노드로 동작하며, 들어오는 패킷을 실시간으로 분석해 포트 스캔 공격을 탐지하고 물리 패널로 경보하는 장치.

초당 수백~수천 개 패킷의 헤더를 해석하고 IP별 접속 기록을 메모리에 유지하는 동시에, 커널 드라이버가 표시 장치 갱신과 입력 인터럽트를 처리하는 구조. 모든 부품은 직접 작성한 커널 디바이스 드라이버로 제어 (GPIO 레지스터 직접 접근).

임베디드시스템 기말 팀 프로젝트.

## 동작

1. raw socket으로 네트워크 카드에 들어오는 모든 패킷 수신, 초당 패킷 수 집계
2. IP·TCP 헤더에서 출발지 IP와 목적지 포트 추출, IP별 최근 5초 접속 기록 유지
3. 같은 IP가 5초 안에 서로 다른 포트 20개 이상에 접속 시도(SYN) 시 포트 스캔으로 판정
4. 경보: 도트 매트릭스 경고 아이콘, 부저, LED 게이지 최대
5. 탐지 시각과 공격자 IP를 `netwatch.log`에 기록
6. 로터리 인코더로 화면 전환(트래픽 / 탐지 건수 / 공격자), 눌러서 경보 확인

패킷 수집과 로터리 입력은 `poll()` 하나로 대기하고, 도트 매트릭스 행 스캔은 커널 타이머가 독립적으로 처리.

## 구성

| 부품 | 역할 | 드라이버 | 담당 |
| --- | --- | --- | --- |
| 7세그먼트 2자리 + 74HC595 ×2 | 초당 패킷 수, 공격자 IP 끝자리 | `/dev/fnd` | 김현희 |
| LED 8개 + 74HC595 | 위협 수준 게이지 | `/dev/ledbar` | 김현희 |
| 8x8 도트 매트릭스 + 74HC595 ×2 | 트래픽 막대그래프, 경고 아이콘 | `/dev/dotmatrix` | 전현준 |
| 로터리 인코더 | 화면 전환, 경보 확인 | `/dev/rotary` | 이명건 |
| 액티브 부저 | 탐지 경보 | `/dev/buzzer` | 이명건 |

응용 프로그램 `netwatch`: 패킷 수집(김현희), 포트 스캔 탐지·로그(전현준), 화면 모드·경보(이명건)

## 핀 배치 (BCM)

| GPIO | 연결 |
| --- | --- |
| 17 / 27 / 18 | 7세그 595 DS / SH_CP / ST_CP |
| 16 / 20 / 21 | LED 게이지 595 DS / SH_CP / ST_CP |
| 5 / 6 / 13 | 도트 매트릭스 595 DS / SH_CP / ST_CP |
| 23 / 24 / 25 | 로터리 CLK(IRQ) / DT / SW(IRQ) |
| 12 | 부저 |

74HC595 VCC는 3.3V.

![회로도](docs/circuit.png)

## 폴더 구조

```
drivers/   부품별 커널 드라이버 (fnd, ledbar, dotmatrix, rotary, buzzer)
include/   드라이버와 응용 프로그램 공용 헤더 (ioctl 번호)
app/       응용 프로그램 netwatch
tests/     드라이버별 테스트 프로그램
```

## 빌드와 실행

```bash
# 드라이버 (예: fnd) — 우분투 VM에서 크로스 컴파일
cd drivers/fnd && make
scp fnd.ko pi@<라즈베리파이IP>:~

# 응용 프로그램
cd app && make
scp netwatch pi@<라즈베리파이IP>:~

# 라즈베리파이에서
sudo insmod fnd.ko
sudo insmod ledbar.ko
sudo insmod dotmatrix.ko
sudo insmod rotary.ko
sudo insmod buzzer.ko
sudo ./netwatch        # raw socket 사용으로 관리자 권한 필요
```

## 문서

- 설계 상세: 추가 예정
- 회로도: [docs/circuit.png](docs/circuit.png)
