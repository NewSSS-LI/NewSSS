# LeaFTL NoCRC32

기존 Vitis 프로젝트와 분리된 32 GiB 실험용 구현이다. 기존 src 및 프로젝트 설정은 그대로 사용 가능하다.

## 학습 매핑

packed/memory.h가 공개 인터페이스다. 연속 물리 주소에 대응하는 논리 페이지를 정렬해 한 번에 최대 256개까지 학습한다. 근사 예측은 상위 계층에서 실제 주소를 확인해야 한다. 갱신 실패 후에는 캐시를 닫고 다시 생성한다.

호스트에서 아래 명령으로 예측기를 빌드할 수 있다. 입력은 오차 범위, 페이지 수, 시작 주소와 논리 페이지 목록이다. 입력 형식은 p1/predict.c를 참고한다.

    zig cc -O2 -ffp-contract=off packed/memory.c p1/predict.c -o predict.exe

보드 통합 후 빌드는 BOARD.md, 검증 도구 통합 후 실험 절차는 TESTING.md를 참고한다.
