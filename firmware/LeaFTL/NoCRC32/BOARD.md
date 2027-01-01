## Cosmos+ 펌웨어

Vitis 2025.1의 ARM GCC와 해당 보드용 BSP의 include/ 및 lib/를 이 디렉터리에 준비한다. lib에는 libxil.a, libxilstandalone.a, libxiltimer.a가 필요하다. build.ps1이 검사하는 보드용 sys_top_wrapper.bit도 별도로 준비한다. BSP, 비트스트림과 생성된 실행 파일은 저장소에 포함하지 않는다.

    ./build.ps1
    ./build.ps1 -Fresh

기본 출력 oob.elf는 LEA3 미디어 복구용이고 fresh.elf는 초기화용이다. Fresh 초기화 승인은 사용자 영역 전체를 지운다. 별도의 BBT 사전 검사가 필요하다. 구형 태그를 자동 변환하지 않는다. 기존 프로젝트의 미디어와 혼용하지 않는다.

CPU0만 사용하며 NAND ECC와 OOB 식별자, 세대, 관리 정보 CRC를 유지한다. 사용자 데이터 전체 CRC는 계산하지 않는다. 태그가 온전해도 손상된 데이터가 전달될 수 있다. 별도 호스트 검증이 필요하며 전원 장애 시 무결성을 보장하지 않는다.

학습 매핑 엔진(#42)이 포함된 상태에서 빌드한다.
