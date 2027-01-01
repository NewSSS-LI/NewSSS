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

전체 검증에는 매핑 엔진(#42)과 보드 펌웨어(#43)가 필요하다.
