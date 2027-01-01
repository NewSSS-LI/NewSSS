# LeaFTL

Cosmos+용 32 GiB 단일 코어 실험 펌웨어다. 실보드 회차 A에 사용한 NoCRC32 구현을 기반으로 한다. 모든 명령은 firmware/LeaFTL에서 실행한다.

## 학습 매핑

packed/memory.h가 공개 인터페이스다. 연속 물리 주소에 대응하는 논리 페이지를 정렬해 한 번에 최대 256개까지 학습한다. 근사 예측은 상위 계층에서 실제 주소를 확인해야 한다. 갱신 실패 후에는 캐시를 닫고 다시 생성한다.

호스트에서 아래 명령으로 예측기를 빌드할 수 있다. 입력은 오차 범위, 페이지 수, 시작 주소와 논리 페이지 목록이다. 입력 형식은 p1/predict.c를 참고한다.

    zig cc -O2 -ffp-contract=off packed/memory.c p1/predict.c -o predict.exe

## Cosmos+ 펌웨어

Vitis 2025.1의 ARM GCC와 해당 보드용 BSP의 include/ 및 lib/를 이 디렉터리에 준비한다. lib에는 libxil.a, libxilstandalone.a, libxiltimer.a가 필요하다. build.ps1이 검사하는 보드용 sys_top_wrapper.bit도 별도로 준비한다. BSP, 비트스트림과 생성된 실행 파일은 저장소에 포함하지 않는다.

    ./build.ps1
    ./build.ps1 -Fresh

기본 출력 oob.elf는 LEA3 미디어 복구용이고 fresh.elf는 초기화용이다. Fresh 초기화 승인은 사용자 영역 전체를 지운다. 별도의 BBT 사전 검사가 필요하다. 구형 태그를 자동 변환하지 않는다. 기존 프로젝트의 미디어와 혼용하지 않는다.

CPU0만 사용하며 NAND ECC와 OOB 식별자, 세대, 관리 정보 CRC를 유지한다. 사용자 데이터 전체 CRC는 계산하지 않는다. 태그가 온전해도 손상된 데이터가 전달될 수 있다. 별도 호스트 검증이 필요하며 전원 장애 시 무결성을 보장하지 않는다.

## 검증

Zig 0.13, Python 3, numpy, bitarray를 사용한다. 공개 구현 비교에는 platformxlab/LeaFTL의 f27cbeb 버전 wiscsee/wiscsim 아래 learnedftl.py와 datacache.py를 p1/에 원본 바이트 그대로 별도 준비한다. p1/upstream.py에서 해시를 확인한다.

    ./p0.ps1 -SkipScale
    ./tests/burst.ps1 -Zig zig -Python python
    ./p1.ps1
    xsdb tests/stats-mock.tcl

실보드 통계는 JTAG 보드를 한 대만 연결하고 LEA_JTAG_SERIAL 환경 변수에 케이블 일련번호를 지정한 뒤 xsdb stats.tcl로 조회한다.

### fio 측정

전용 실험 장치에서만 실행한다. a와 b 모두 사용자 데이터를 덮어쓴다. 각각 별도로 초기화한 상태에서 시작한다. 0000:01:00.0, Cosmos+ OpenSSD, 32 GiB 및 미사용 상태를 확인한다. 실제 사용한 ELF의 SHA256을 FW_SHA256으로 지정한다. 이는 호스트가 기록하는 값이며 보드에서 읽은 값은 아니다.

    sudo env FW_SHA256="$FW_SHA256" bash fio-check.sh a

회차 A는 bench/fio-check 조건의 순차 쓰기, 순차 읽기, 랜덤 읽기를 수행한다. b는 랜덤 쓰기만 수행한다. fio 오류 및 처리 바이트 수를 확인하며 데이터 내용 검증은 별도다.
