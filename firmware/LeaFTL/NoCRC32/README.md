# LeaFTL NoCRC32

기존 Vitis 프로젝트와 분리된 32 GiB 실험용 구현이다. 기존 src 및 프로젝트 설정은 그대로 사용 가능하다.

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
