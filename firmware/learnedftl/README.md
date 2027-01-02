# LearnedFTL on Cosmos+ OpenSSD

LearnedFTL(Wang et al., HPCA'24)을 Cosmos+ OpenSSD Micron 8C2W 보드용으로 이식한 펌웨어입니다. GreedyFTL(`run-gftl3`)을 복제해 주소 변환, 할당, GC를 교체했습니다.

모델은 논문 설정대로 k, b를 2B float16으로 저장하고, 학습과 예측은 float32로 계산합니다. 정수 연산만 쓰는 고정소수점 버전은 비교용으로 [`../learnedftl-fixed`](../learnedftl-fixed)에 있습니다. 설계와 논문·레포 분석은 [`docs/learnedftl_analysis.md`](../../docs/learnedftl_analysis.md)를 참고하세요.

**현재 상태:** 고정소수점 버전은 보드에서 FIO 검증을 통과했습니다. float16 버전은 PC 시뮬레이터 검증과 ARM 빌드까지 완료했고, **보드에서는 아직 실행하지 않았습니다.**

## 폴더 구성

- `src/`: 펌웨어 소스 (`lftl_*`가 새 코드)
- `test/sim_main.c`: 실제 코어 코드를 시뮬레이션 NAND 위에서 돌리는 검증 프로그램
- `test/results/`: 시뮬레이션 결과
- `build_arm.sh`: SDK 워크스페이스를 열지 않고 빌드 여부를 확인하는 스크립트

## 보드에 올리기

작업 원본은 `cosm-plus-sys.sdk/run-lftl`에 있습니다. 한글 경로에서는 SDK가 깨지므로 영문 경로를 유지하세요.

1. SDK에서 `File → Import → Existing Projects into Workspace`로 `run-lftl`을 가져와 빌드합니다. 워크스페이스에 `run-gftl3_bsp`가 있어야 합니다. `_Float16`을 쓰므로 컴파일 옵션에 `-mfp16-format=ieee`가 필요하며, `.cproject`에 이미 들어 있습니다.
2. **첫 실행은 검증 모드로 합니다.** `src/lftl_config.h`에서 `LFTL_SHADOW_CHECK`를 `1`로 바꾸고 빌드합니다. 모든 변환을 전체 매핑표와 비교하고, 불일치하면 UART에 `[LFTL FATAL]`을 출력한 뒤 멈춥니다.
3. `Xilinx Tools → Program FPGA`(기존 비트스트림)를 실행한 뒤 `Run As → Launch on Hardware`로 실행합니다.
4. UART 부팅 로그를 확인합니다.
   ```
   [ LearnedFTL: 1999 groups, 2152 KB metadata, model on, CMT 8192 entries ]
   [ storage capacity 117904 MB ]
   ```
   불량 블록이 있으면 그룹 수와 용량이 조금 줄 수 있습니다.

## 첫 동작 확인

아래 명령은 지정한 장치의 데이터를 덮어씁니다. **먼저 `/dev/nvme0n1`이 보드인지 반드시 확인하세요.** 호스트 내장 SSD로 장치명이 넘어간 사고가 있었고, 그 상태로 실행하면 내장 SSD의 데이터가 지워집니다.

```bash
lspci | grep -i non-volatile     # Xilinx Device 7028 확인
sudo nvme list                   # 용량 약 118GB의 장치가 어느 이름인지 확인

# 데이터 무결성 확인. --norandommap이 없으면 FIO가 루프마다 모든 블록을 정확히 한 번씩
# 쓰므로 옛 라인이 통째로 무효가 되어 GC가 돌지 않음 (실측: 8루프에 gcGroups 0)
sudo fio --name=verify --filename=/dev/nvme0n1 --rw=randwrite --norandommap --randrepeat=0 --bs=16k --size=2G --loops=8 \
    --ioengine=libaio --direct=1 --iodepth=4 --verify=crc32c --do_verify=1
```

FIO가 끝나고 2초가 지나면 UART에 통계가 출력됩니다.

| 항목 | 확인할 내용 |
|---|---|
| `modelRejected` | **항상 0**이어야 함. 0이 아니면 버그 |
| `readModelHits`, `readCmtHits`, `readTpMisses` | 읽기 경로 비율. `readTpMisses`가 double read |
| `gcGroups`, `gcCopiedPages`, `tpWrites` | WA = (hostWrites + gcCopiedPages + tpWrites) / hostWrites |
| `gcMs`, `trainUs` | GC 전체 시간과 학습 시간 (논문 Fig. 17 비교용) |

문제가 없으면 `LFTL_SHADOW_CHECK`를 `0`으로 되돌리고 다시 빌드한 뒤 성능을 측정하세요. Shadow 검사가 켜져 있으면 측정값이 왜곡됩니다.

## Translation superblock 확보 방식과 GC 시작 조건 (2026-12-22)

GC 시작 조건과 victim, GC 범위는 논문(Section III-D, III-E2)을 따릅니다. 논문 문장: "When there are no empty flash blocks or the cumulative number of flash blocks allocated to this GTD entry group reaches a threshold, GC is performed on the GTD entry group with the most invalid data pages." 논문에는 translation page를 어디에 얼마나 두는지와 임계값 수치가 없어서, 그 부분은 [LearnedFTL 저자 레포](https://github.com/astlxmu/LearnedFTL)([`ld-tpftl.c`](https://github.com/astlxmu/LearnedFTL/blob/main/hw/femu/bbssd/ld-tpftl.c))의 방식과 값을 썼습니다.

superblock은 모든 채널/die에서 같은 번호의 block을 묶은 단위입니다. 코드의 이름(`lineCnt`, `LFTL_GC_LINE_THRESHOLD` 등)과 저자 레포는 이것을 line이라고 부릅니다.

- **Translation page:** translation superblock을 미리 예약하지 않습니다(예전에는 3개 고정). translation page의 현재 superblock을 data와 같은 free superblock list에서 필요할 때 가져옵니다(레포의 `trans_wp`). translation GC는 모든 translation superblock의 live translation page를 새 superblock 하나로 옮기고 옛 superblock을 free list에 돌려줍니다(레포의 `batch_gtd_do_gc`).
- **GC 시작:** 그룹이 새 superblock이 필요할 때 아래 순서로 판단합니다(`AllocSlice`).
  1. 그 그룹이 superblock을 5개(`LFTL_GC_LINE_THRESHOLD`) 가졌으면 free superblock 수와 상관없이 invalid page가 가장 많은 그룹을 GC합니다(논문의 그룹 임계값과 victim). 할당 한 번에 한 번만 하고, 다른 그룹을 GC했으면 그 그룹은 2, 3으로 넘어갑니다. 논문에는 그 뒤 그룹이 어떻게 하는지가 없어서, GC를 반복하지 않고 superblock을 받게 했습니다.
  2. 아니면 free superblock이 3개 미만(`LFTL_GC_FREE_LINE_THRESHOLD`)일 때 GC합니다(논문의 "free block이 없을 때"). translation superblock이 5개 이상이면 translation GC, 아니면 invalid page가 가장 많은 그룹을 GC합니다(논문의 victim). 이때 후보는 superblock을 2개 이상 가진 그룹과 지금 쓰는 그룹입니다. superblock 1개인 그룹은 GC해도 free superblock이 늘지 않아, 그런 그룹이 계속 뽑히면 free superblock이 바닥납니다(논문에 없는 조건). free superblock을 3개 남겨 두는 것은 GC가 항상 옮겨 쓸 superblock을 갖게 하려는 것으로, GreedyFTL, DFTL의 free superblock 임계값과 같은 역할입니다.
  3. 둘 다 아니면 free superblock을 하나 가져옵니다.
- **GC 범위와 재학습:** 그룹 GC는 그 그룹의 superblock 전부에서 valid page를 새 superblock으로 옮기고, 그룹의 translation page 하나를 다시 쓰고, 그룹 모델 전체를 다시 학습합니다.
- **임계값:** 5와 3은 저자 레포 값(`gc_threshold`, `free_line_threshold`)입니다.
- **저자 레포와 다른 점:** 저자 레포(`should_do_gc_v3`)는 translation superblock이 5개가 되면 free superblock 수와 상관없이 translation GC를 합니다. free superblock이 3개 미만일 때는 다 찬 순서로 첫 superblock(주인 그룹이 superblock 2개 이상)을 골라 대개 그 superblock 하나만 옮기고, 옮긴 page가 많은 범위만 다시 학습합니다(`line_do_gc`, `TRAIN_THRESHOLD`). 또 translation page 할당(`TpAllocSlice`)은 그룹 GC 안에서도 불리므로 translation GC만 합니다(재귀 방지). free superblock이 적을 때 translation superblock이 2개 이상이면 모읍니다. translation superblock은 32개(`LFTL_TP_MAX_LINES`, bookkeeping 한도)가 되면 free superblock이 많아도 모읍니다.
- **확인:** PC 시뮬레이터(256 superblock, 2048 superblock) 통과(데이터 정합성 PASS, `modelRejected 0`). 보드(32GB 모드)에서 32GB 순차 쓰기 뒤 16KB random write 6GB를 fio verify로 확인해 오류 0(그룹 GC 1,085회, `modelRejected 0`).

## 모델 piece (2026-12-31)

모델은 논문(Section III-B)의 `<k, b, off>[N]` 배열과 bitmap입니다. piece 개수 N은 모든 모델에서 59로 고정하고(`LFTL_PIECES_PER_GROUP`), piece 경계는 학습으로 정합니다.

- **N = 59:** 논문은 LPN 512개에 piece 8개(Section IV-A, "8 pieces are set by default")로, piece당 평균 64 LPN입니다. 이 보드의 그룹은 LPN 3,776개라 같은 비율이면 3,776 / 64 = 59입니다. 논문에 N을 고르는 기준은 없습니다. N을 고정하지 않으면 최악의 경우 모델 전체가 전체 mapping table보다 커집니다.
- **예측식:** piece n의 LPN은 `ref + round(k[n] × x + b[n])`로 예측합니다. x는 그룹 시작 LPN부터 셉니다(논문의 y = k_n(LPN − LPNstart) + b_n).
- **GC 학습:** valid LPN을 LPN 순서로 greedy linear regression으로 나눕니다(Section III-E2). 오차 한계는 0입니다(반올림한 예측이 정확해야 함. 논문에 값 없음). segment가 59개를 넘으면 맞히는 LPN이 가장 많은 59개를 남기고, 나머지 구간은 앞 piece 범위에 붙습니다(논문에 없음).
- **순차 초기화:** 연속 구간의 시작 LPN이 속한 piece를, 구간 길이가 그 piece의 bitmap 1 개수보다 크면 새 선형 모델로 바꿉니다. 겹치는 다음 piece의 off는 구간 끝 다음으로 늘립니다(Section III-E1, Fig. 10). 바꾼 piece의 구간 밖 LPN은 bitmap 0이 되고, 범위가 0이 된 piece는 다음 GC까지 비워 둡니다(논문에 없음).
- **크기:** 모델 하나 870B(ref 4B, off, k, b 59개씩 2B, bitmap 512B).
- **확인:** 보드(32GB 모드)에서 32GB 순차 쓰기 뒤 16KB random write 6GB를 fio verify로 확인해 오류 0(`modelRejected 0`).

## 측정 권장안

기존 조건(`bs=128k`, 2GB)은 요청 하나가 8개 슬라이스라 모델 효과가 잘 드러나지 않습니다. 논문의 효과를 보려면 작은 블록과 넓은 범위가 필요합니다.

```bash
# 1. 전체 용량 순차 채우기 (약 118GB)
sudo fio --name=fill --filename=/dev/nvme0n1 --rw=write --bs=128k --ioengine=libaio --direct=1 --iodepth=32
# 2. 랜덤 읽기
sudo fio --name=rr --filename=/dev/nvme0n1 --rw=randread --bs=16k --runtime=60 --time_based \
    --ioengine=libaio --direct=1 --iodepth=32
```

비교 대상은 `lftl_config.h`로 전환합니다.

| 구성 | 설정 | 용도 |
|---|---|---|
| LearnedFTL | 기본값 | |
| TPFTL | `LFTL_ENABLE_MODEL=0` | **모델 효과만 비교** |
| TPFTL, 같은 메모리 | `LFTL_ENABLE_MODEL=0`, `LFTL_CMT_CAPACITY=65536` 또는 `131072` | 같은 DRAM을 캐시에 썼을 때와 비교 |
| GreedyFTL | `run-gftl3` | 상한선 |

`LFTL_CMT_CAPACITY`는 2의 거듭제곱이어야 합니다.

## 시뮬레이터 실행

`_Float16`을 지원하는 GCC 12 이상이 필요합니다. Vivado에 포함된 GCC 6.2는 지원하지 않으므로 WinLibs GCC 16.2를 `C:/tools/winlibs`에 풀어 사용합니다.

```bash
export PATH=/c/tools/winlibs/mingw64/bin:$PATH
cd test && mkdir -p build
gcc -std=gnu99 -O2 -DLFTL_HOST_TEST -DLFTL_SHADOW_CHECK=1 -DUSER_BLOCKS_PER_DIE=256 -DLFTL_GROUP_SPAN=3840 -I../src \
    sim_main.c ../src/lftl_core.c ../src/lftl_model.c ../src/lftl_cmt.c -o build/sim.exe
./build/sim.exe 1
```

라인 수를 줄이면 빠르게 돌지만, 여유 라인 수는 줄어듭니다. 256라인에서는 `LFTL_GROUP_SPAN=3776`이 라인 부족으로 시작되지 않을 수 있으니 3840을 쓰세요. 실제 보드 규모는 `USER_BLOCKS_PER_DIE=2048`이며 수 분 걸립니다.
