# 보드 스펙

> **2026-12-20부터 낸드 모듈이 바뀌었다.** 지금 보드에 꽂힌 것은 Micron 256Gb 칩(`NW657`) 모듈이고, 앞으로 이 모듈로 실험한다. 아래 "현재 낸드 모듈"이 지금 기준이다. 그 뒤의 "이전 낸드 모듈" 절은 2026-11까지의 측정(128Gb 칩 `NQ466`)을 해석할 때만 본다.

## 현재 낸드 모듈 (2026-12-20~)

### 꼭 지킬 것
1. **bitstream은 2025.1을 쓴다.** 19.1 bitstream에서는 이 모듈의 erase가 계속 실패했고 2025.1에서는 성공했다.
   - 파일: CRZ 레포의 [CosmosPlus/2025.1/Micron_NAND/ws/cosmosplus/hw/sdt/sys_top_wrapper.bit](https://github.com/CRZ-Technology/OpenSSD-OpenChannelSSD/blob/41c5cad5fe33d3f209fa5d44eecc9ff9339f1aab/CosmosPlus/2025.1/Micron_NAND/ws/cosmosplus/hw/sdt/sys_top_wrapper.bit) (커밋 `41c5cad`, sha256 `c71257d6…`)
   - 같은 폴더의 [ps7_init.tcl](https://github.com/CRZ-Technology/OpenSSD-OpenChannelSSD/blob/41c5cad5fe33d3f209fa5d44eecc9ff9339f1aab/CosmosPlus/2025.1/Micron_NAND/ws/cosmosplus/hw/sdt/ps7_init.tcl)은 19.1과 내용이 같다. Xilinx SDK(xsct) 2019.1로 올리면 된다. Vivado 2025.1은 설치하지 않아도 된다.
   - 19.1과 2025.1의 PL 주소는 `XPAR_IODELAY_IF_0_BASEADDR` 하나만 다르고, 이 값은 호출되지 않는 `nfc_set_dq_delay`에서만 쓴다. 그래서 2019.1 SDK로 빌드한 기존 ELF를 다시 빌드하지 않고 2025.1 bitstream에 올려도 된다(아래 검증 결과).
   - 다른 README에 적힌 "19.1 `sys_top_wrapper.bit` 사용" 안내는 이전 모듈 기준이다.
2. **`nsc_driver.c`의 `way_table`은 이 칩에서 way 1 → CE4여야 한다** (`MT29F256G08CEECB` 줄이 `{0, 4, ...}`).
   - 이 레포의 `firmware/` 아래 FTL(greedyftl, dftl, tpftl, learnedftl, learnedftl-fixed, LeaFTL)은 모두 이미 `{0, 4, ...}`라 고칠 것이 없다.
   - **CRZ 2025.1의 GreedyFTL 소스([run-gftl3/nsc_driver.c](https://github.com/CRZ-Technology/OpenSSD-OpenChannelSSD/blob/41c5cad5fe33d3f209fa5d44eecc9ff9339f1aab/CosmosPlus/2025.1/Micron_NAND/ws/run-gftl3/nsc_driver.c))는 `{0, 1, ...}`이라 그대로 쓰면 안 된다.** way 1의 ReadId가 `ff`로 나오고 ch2 way1에서 멈춘다(2026-12-20 보드에서 확인). 2025.1에서 가져올 것은 bitstream뿐이다.
   - **CRZ 문서의 CE 번호는 실측과 반대다.** 문서는 새 모듈 = CE1, 이전 모듈 = CE4라고 하고 2025.1 소스도 그렇게 돼 있다. 하지만 우리 보드에서는 새 모듈이 CE4(2025.1 bitstream), 이전 모듈이 CE1(19.1 bitstream)로 동작했다. 이유는 모른다. 실측을 따른다.
3. **이전 모듈의 측정값과 바로 비교하지 않는다.** 칩이 다르므로 비교할 FTL은 모두 이 모듈에서 다시 잰다.
4. 부팅 중 `Press 'X' to re-make the bad block table`에서 **X를 누르지 않는다.** bad block table은 16개 die 모두 이미 있다.

### 칩
| 항목 | 현재 모듈 | 이전 모듈 |
|---|---|---|
| 칩 표면 표시 | `7WC2D` / `NW657` | `91E22` / `NQ466` |
| 부품 번호 (Micron FBGA 디코더) | **MT29F256G08CEECBH6-12:C** | MT29F128G08CBCEBJ4-37ITR:E |
| 칩 용량 | 256Gb MLC | 128Gb MLC |
| 칩 1개의 die / CE / R/B | 2 / 2 / 2 | 1 / 1 / 1 |
| die당 block | **2,096** (2 plane x 1,048) | 2,192 (4 plane x 548) |
| 펌웨어가 쓰는 block + 예비 block | 2,048 + **48** | 2,048 + 144 |
| page | 16,384 + **1,872** 바이트 | 16,384 + 2,208 바이트 |
| block당 MLC page | 512 | 512 |
| Device ID | `2C 84 64 54 A9 00` | `2C 84 44 34 AA 00` |
| 펌웨어의 way 1 | CE4 | CE1 |
| 수명 (데이터시트) | MLC 3,000회. SLC 수명은 적혀 있지 않다 | MLC 3,000회 / SLC 25,000회 |
| 동작 온도 | 0~70°C | -40~85°C (IT) |

- 데이터시트: CRZ 레포의 [CosmosPlus/DOC/L95B_128_256_512Gb_1Tb_2Tb_Async_Sync_NAND.pdf](https://github.com/CRZ-Technology/OpenSSD-OpenChannelSSD/blob/41c5cad5fe33d3f209fa5d44eecc9ff9339f1aab/CosmosPlus/DOC/L95B_128_256_512Gb_1Tb_2Tb_Async_Sync_NAND.pdf). MLC array 성능: page read 최대 115us, program 보통 1,600us, block erase 보통 3ms.
- **칩 수:** 모듈당 **앞면에만 4개**, 보드 전체 8개(보드 사진, CRZ 문서). 칩 하나에 128Gb die가 2개라서 모듈당 4 channel x 2 way, 보드 전체 **16 die**다. 이전 모듈(칩 16개 x die 1개)과 die 수가 같고, 펌웨어가 16개를 모두 쓴다.
- **용량:** 16 die x 16GiB = MLC 256GiB. LSB page만 쓰므로 128GiB. 이전 모듈과 같다.
- **LSB page만 쓰는 이유 (CRZ 문서):** MSB page까지 쓰면 ECC 오류 비트가 많아져 복구가 안 되는 경우가 있다. block당 512 page 중 shared pages 표의 첫 번째 page 256개만 쓴다.
- **ECC (CRZ 문서):** data 256바이트마다 spare 23바이트로 13비트까지 정정. 이전 모듈과 같다.
- **CRZ가 적은 성능:** read 402MB/s, write **128MB/s** (이전 모듈은 403 / 220MB/s). 측정 조건은 문서에 없다. 새 모듈은 write가 느리다.
- CRZ 문서: CRZ Technology, "OpenSSD Micron NAND module 변경" Rev 1.0 (2026-03-12). 두 모듈의 차이와 펌웨어 수정 내역이 정리돼 있다.

### 펌웨어에서 보이는 구성
- 펌웨어가 쓰는 구성은 이전 모듈과 같다: 8 channel x 2 way = **16 die**, die당 user block 2,048개, block당 256 page, page(slice) 16KB.
- 호스트에 보이는 용량: 전체 모드 117,904MB (123,631,304,704바이트). 32GB 실험 모드(`-DEXP_LOGICAL_GB=32`)에서는 34,359,738,368바이트다.
- **LSB page만 쓰는 방식:** user page 번호를 LSB page 번호로 바꿔 보낸다(`request_schedule.c`의 `Vpage2PlsbPageTranslation`, 이 칩에만 적용). 이전 칩은 칩의 SLC 모드(pSLC)로 동작했지만 이 칩의 데이터시트에는 SLC 모드 설명이 없다.
- bad block (2026-12-20 부팅 로그): user 영역 55개(die마다 2~10개), 예비 영역 412개. user 영역의 bad block은 예비 block으로 모두 대체됐다("No reserved block" 메시지 없음).

### 데이터 검증 (2026-12-20)
방법: fio `verify=crc32c`로 쓰고 다시 읽어 비교했다. 속도에는 checksum 계산이 들어 있어 성능 측정값으로 쓰지 않는다.

**모듈 전체 용량 (2025.1 bitstream + CRZ 2025.1 GreedyFTL에서 way 1만 CE4로 고친 빌드, 115.1GB 모드)**

| 단계 | 내용 | 비교한 양 | data 오류 | write / read |
|---|---|---|---|---|
| 1 | 앞쪽 sequential write 128K | 99.1GiB | 0 | 231 / 461 MB/s |
| 2 | 나머지 sequential write 128K | 16GiB | 0 | 232 / 457 MB/s |
| 3 | 가득 찬 상태에서 16K random overwrite (QD32) | 16GiB | 0 | 231 / 499 MB/s |
| 4 | 3단계 뒤 앞쪽을 다시 read | 99.1GiB | 0 | - / 469 MB/s |

UART에 NAND program/read/erase 실패와 ECC 경고가 없었다. 3단계는 쓴 양으로 보면 GC가 일어나지만, 속도가 그대로라 valid page 복사는 적었던 것으로 보인다. 전원을 껐다 켠 뒤의 데이터 보존은 확인 대상이 아니다(펌웨어가 부팅 때 user block을 erase한다).

**이 레포의 FTL (32GB 모드, 2019.1 SDK로 빌드한 ELF를 다시 빌드하지 않고 2025.1 bitstream에 올림)**

단계는 위와 같고 나누는 크기만 다르다: sequential write 16GiB + 16GiB, 뒤쪽 16GiB를 16K QD32로 random overwrite, 앞쪽 16GiB 다시 read.

| FTL | data 오류 (4단계 합) | UART NAND 오류 | random overwrite 속도 | 비고 |
|---|---|---|---|---|
| LearnedFTL (`firmware/learnedftl`, main) | 0 | 없음 | 14.5 MB/s | 3단계에서 group GC 3,031번 |
| GreedyFTL (`firmware/greedyftl`, #31 머지 전) | 0 | 없음 | 43.3 MB/s | |
| DFTL (`firmware/dftl`, #32 머지 전) | 0 | 없음 | 12.3 MB/s | sequential read 약 56~58 MB/s (이전 모듈에서도 65 MB/s로 느렸다) |
| TPFTL (`firmware/tpftl`, #32 머지 전) | 0 | 없음 | 13.7 MB/s | |

**main `8013a18`의 GreedyFTL (#31 superblock GC 포함, 2026-12-21, 짧은 검증)**

| 단계 | 내용 | data 오류 | write / read |
|---|---|---|---|
| 1 | 32GiB 전체 sequential write 512K 후 다시 read | 0 | 246 / 547 MB/s |
| 2 | 가득 찬 상태에서 16K random overwrite 6GiB (QD32) | 0 | 62.9 / 497 MB/s |

UART에 NAND 오류가 없었다. 2단계는 여유 공간(약 4GiB)보다 많이 써서 GC가 일어나는 조건이다. 이 펌웨어는 GC 횟수를 출력하지 않아 횟수는 세지 않았다.

- 지금 main의 DFTL, TPFTL(#32의 superblock GC)은 이 모듈에서 아직 돌려 보지 않았다.
- learnedftl-fixed와 LeaFTL은 CE 설정만 코드로 확인했고 이 모듈에서 돌려 보지 않았다.

### 알려진 특이점
- **ch0 way1의 ReadId가 이상하게 읽힌 적이 있다**(`84 64 64 54 00 00` 2번, `84 64 64 A9 00 00` 1번. 정상은 `2C 84 64 54 A9 00`). 2026-12-20 부팅 3번에서 나왔고, 그 뒤 부팅 5번은 모두 정상이었다. data 오류는 없었다. 원인은 모른다.
- 펌웨어를 다시 올린 뒤 PCI rescan만으로는 호스트가 보드를 못 찾은 적이 있다(2025.1 bitstream). 호스트를 재부팅하면 잡힌다.

### 호스트가 보드를 못 찾을 때 (2026-12-20에 겪은 일)
- 호스트 본체의 PCIe 어댑터 카드(One Stop Systems `OSS-PCIe-HIB25-x8`) LED를 본다. `CBL x4/x8`만 켜지고 **`EDGE x4/x8`이 꺼져 있으면 카드가 메인보드 슬롯에 덜 꽂힌 것**이다. 전원을 끄고 카드를 다시 꽂으면 된다.
- 정상이면 `lspci`에 `01:00.0 ... Xilinx Corporation Device 7028`이 나오고 link는 5GT/s x8이다.
- 부팅 로그가 `Wait until FTL reset complete`에서 멈추면 낸드 모듈 쪽이다(모듈이 없거나, 덜 꽂혔거나, bitstream 또는 `way_table`이 안 맞음).

---

# 이전 낸드 모듈과 공통 정보

이 아래의 "NAND Flash", "용량", "칩 수 확인" 절은 **이전 모듈(128Gb, `NQ466`)** 기준이다. 플랫폼, 용어, 호스트 인터페이스, 개발 환경은 지금도 같다.

확인 방법: 실제 물리 보드에 `CosmosPlus_OpenSSD_Micron_8C2W_19.1` 펌웨어를 JTAG로 올리고 UART 부팅 로그로 직접 확인, 해당 프로젝트의 `ftl_config.c` 소스코드 대조. 2026-11-16에 칩 표면 번호(Micron FBGA 디코더), Micron 데이터시트, 판매사 페이지, 보드 사진으로 다시 확인했다. 튜토리얼 문서 추측이 아니라 실측/실증 기반.

## 용어
- **낸드 모듈**: 보드의 SO-DIMM 슬롯에 꽂는 파란색 기판. 보드에 2개 꽂혀 있다.
- **칩**: 낸드 모듈 위의 검은색 NAND 패키지. 모듈 앞면과 뒷면에 4개씩, 모듈당 8개, 보드 전체 16개다.
- **다이(die)**: 칩 안에 들어 있는 실제 플래시 단위. 펌웨어가 "채널 x 웨이"로 하나씩 골라 명령을 보내는 대상이다. 이전 칩은 칩 1개 = 다이 1개 = CE 1개, 현재 칩은 칩 1개 = 다이 2개 = CE 2개다.

## 플랫폼
- **보드**: Cosmos+ OpenSSD (보드 인쇄: "COSMOS REV 2.1 / OPENSSD 2.1", Hanyang University ENC Lab, CRZ Technology)
- **레포/프로젝트**: `CRZ-Technology/OpenSSD-OpenChannelSSD` → `CosmosPlus/OpenSSD/Micron_NAND_64GB/CosmosPlus_OpenSSD_Micron_8C2W_19.1`
  - 레포 README 설명: "OpenSSD project w/ Micron 8Channel 2Way NAND module on CosmosPlus board". 2025년 최신판(`CosmosPlus/2025.1/Micron_NAND/CosmosPlus_OpenSSD_Micron_8C2W`)도 8C2W다.
- **FPGA/SoC**: Xilinx Zynq-7000 (XC7Z045-FFG900-3), FPGA에 NAND 컨트롤러 8개(T4NFC 0~7)
- **CPU**: ARM Cortex-A9 듀얼코어 1GHz (PS 영역)
- **DRAM**: 1GB DDR3
- **개발 툴체인**: Vivado/Xilinx SDK 2019.1 (현재 모듈은 비트스트림만 2025.1)
- **구매 페이지**:
  - 보드: https://crz-mart.com/shop/shopdetail.html?branduid=1914663 — 스펙에 "NAND Module"만 있고 채널·웨이·용량은 없다. 낸드 모듈은 별도 옵션(+670,000원).
  - 낸드 모듈: https://crz-mart.com/shop/shopdetail.html?branduid=1981812 — "64GBytes Micron NAND Module for Cosmos+ OpenSSD", "4 x 128Gbit Micron MLC NAND", "Support 4channel 4way NAND Flash Interface", "Compatible Cosmos OpenSSD Main Board". 실제 모듈과 다르다. 아래 "칩 수 확인" 참고.

## NAND Flash (이전 모듈, ~2026-11)
- **칩 표면 표시**: `91E22` / `NQ466` (보드 사진, 2026-11-16)
- **칩 부품 번호**: **MT29F128G08CBCEBJ4-37ITR:E** (Micron FBGA 디코더에서 NQ466 조회, 2026-11-16)
  - 디코더 결과: "MLC 128G X8 VBGA", 분류 obsolete-mlc-nand (단종)
  - 조회 방법: `https://www.micron.com/content/micron/us/en/sales-support/design-tools/fbga-parts-decoder/_jcr_content.products.json/getpartbyfbgacode/-/-/-/en_US/-/-/NQ466`
- **칩 구성** (데이터시트 `CosmosPlus/DOC/L05B_128-256-512Gb_MLC_Fortis_Flash_NAND.pdf` 1~2쪽, Micron "Fortis Flash"):
  - 부품 번호의 분류 문자 `B` = **다이 1개, CE 1개, R/B 1개**. 칩 1개 = 다이 1개다. (같은 계열 256Gb `E`는 다이 2개, 512Gb `M`은 다이 4개)
  - 다이 용량 128Gb(16GiB, MLC), 4 plane x 548 블록 = **2,192 블록**, 블록당 MLC 512 페이지, 페이지 16,384 + 2,208 바이트
  - 수명: MLC 3,000회 / **SLC 25,000회** P/E. 칩이 SLC(pSLC) 모드를 공식 지원한다.
- **Device ID**: `2C 84 44 34 AA 00` (부팅 시 ch0 way0의 `ReadId`와 `ftl_config.c`의 NAND ID 테이블 대조). 펌웨어가 이 칩을 `MT29F128G08CBCEB`로 인식하고 여분 영역 2,208바이트, 예비 블록 144개(2,048 + 144 = 2,192)로 설정한다. 부팅 로그의 불량 블록 번호가 2,191번까지 나와 데이터시트와 맞는다.
- **동작 모드**: **pSLC (pseudo-SLC)**. MLC 셀에 1비트만 쓴다. 용량은 MLC의 절반이고 쓰기가 빠르며 수명이 길다.
  - NAND 명령: `T4NSC_CMD_PROGRAM_PAGE_PSLC`, `T4NSC_CMD_READ_PAGE_TRIGGER_PSLC`, `T4NSC_CMD_READ_TRANSFER_PSLC` (`nsc_driver.c`)
  - 블록당 MLC 512 페이지 중 LSB 페이지 256개만 쓴다(`Vpage2PlsbPageTranslation`).
  - 설정 `BITS_PER_FLASH_CELL = SLC_MODE`. `CheckConfigRestriction`이 SLC_MODE가 아니면 assert로 멈춘다. 즉 Micron 공식 펌웨어(19.1, 2025.1)와 Toshiba 펌웨어는 MLC 모드를 막아 두었다. Hynix 8C8W 펌웨어만 MLC를 허용하지만 기본값은 SLC다. 막아 둔 이유는 문서에 없다.
- **구성**: 8채널 x 2웨이 = **16 다이** (펌웨어 `USER_WAYS 2`, FPGA 채널 8개)
  - 부팅 로그에 ch 0~7 x way 0~1, 16개 다이 각각의 불량 블록 표가 있다.
  - 이 칩은 `way_table`이 그대로(웨이 0 → CE0, 웨이 1 → CE1)라서, 웨이 2개 = 채널마다 CE가 다른 칩 2개다.
  - 32GB 측정에서 16개 다이 모두에 데이터를 쓰고 RocksDB·fio 데이터 검증을 통과했다. 웨이 0과 1이 같은 칩을 가리킨다면 서로 덮어써서 검증이 실패했을 것이다. 따라서 16개 다이는 서로 다른 실제 다이다.
- **펌웨어가 쓰는 블록**: 다이당 2,048 블록(user blocks), 블록당 256 페이지(pSLC)
- **페이지 크기(FTL 기준)**: 16,384 Bytes (16KB) data + 256 Bytes spare
- **매핑 단위(slice)**: 1 slice = 1 page = 16KB (full page-level mapping)

## 용량 (이전 모듈)
| 항목 | 계산 | 값 |
|---|---|---|
| 칩(다이) 수 | 8채널 x 2웨이 | 16 |
| 플래시 실제 용량 (MLC) | 16 x 128Gb(16GiB) | 256GiB |
| pSLC로 쓰는 용량 | 16 x 2,048 블록 x 256 페이지 x 16KB | 128GiB (131,072MB) |
| 호스트에 보이는 용량 | 131,072 − 여유 블록 64 − OP 10% 13,104 − 불량 0 | **117,904 MB** (부팅 로그 `[ storage capacity 117904 MB ]`) |
| MLC로 썼다면 | | 약 236GB |

- 32GB 실험 모드(`-DEXP_LOGICAL_GB=32`): 16개 다이 모두 쓰고 다이당 2,048 블록 중 570 블록만 쓴다(약 36.5GB, 여유 공간 약 11%). 채널·웨이는 줄이지 않는다.

## 칩 수 확인 (이전 모듈, 2026-11-16)
- 낸드 모듈 **앞면 4개 + 뒷면 4개 = 모듈당 칩 8개, 보드 전체 16개** (사용자가 뒷면 직접 확인). 칩 1개 = 다이 1개이므로 다이 16개 = 8채널 x 2웨이와 맞는다. 낸드 모듈 1개가 4채널 x 2웨이를 맡는다.
- 판매 페이지의 "4 x 128Gbit, 64GB"는 모듈 한 면 기준이거나 이전 세대 Cosmos 보드용 문구로 보인다("Compatible Cosmos OpenSSD Main Board"). 실제 모듈은 칩 8개, 128GB(MLC)다.
- "4channel 4way"는 낸드 모듈이 지원하는 최대 인터페이스로 보인다. 이 보드는 모듈당 4채널 x 2웨이만 쓴다.

## 용어 주의: "다이"가 문서마다 뜻이 다르다
- **Micron 데이터시트의 die**: 칩 안의 실리콘 조각 1개(= LUN). 이 칩은 칩 1개 = die 1개 = LUN 1개 = CE 1개.
- **Cosmos+ 펌웨어의 die**: `USER_DIES = 채널 x 웨이`. 웨이는 CE(칩 선택 신호) 하나다. 즉 펌웨어의 die는 "CE 하나로 고르는 대상"이고, 그 안에 LUN이 `LUNS_PER_DIE`개 있다.
  - Micron 8C2W 펌웨어: `LUNS_PER_DIE 1` → 펌웨어 die 1개 = 칩 1개 = 실리콘 die 1개.
  - Hanyang 레포(Hynix 8Ch8Way) 펌웨어: `LUNS_PER_DIE 2` → 펌웨어 die 1개 안에 LUN 2개. Hynix 칩 기준이고 우리 칩과 무관하다.

## 참고: 공식 튜토리얼 성능 그래프와의 관계
- `Cosmos+ OpenSSD 2017 Tutorial.pdf` 슬라이드 164~167의 성능 그래프는 **Hynix 8채널 x 8웨이 모듈**(64 다이) 기준이다. 우리 낸드 모듈(Micron, 16 다이)과 칩이 다르다.
- 같은 시기 공식 레포 https://github.com/Cosmos-OpenSSD/Cosmos-plus-OpenSSD (한양대, 마지막 갱신 2022-07)의 GreedyFTL 2.7.0/3.0.0도 Hynix 8Ch8Way 기준이다: 페이지 16,384 + 1,664 바이트, 블록당 MLC 256 페이지, LUN당 4,096 블록, 다이당 LUN 2개, `USER_WAYS 8`. 기본값은 `SLC_MODE`이고 MLC도 허용한다. Micron 낸드 모듈용 코드는 이 레포에 없다.
- 비교 기준: 8ch-8way 그래프를 1/4(다이 64 → 16)로 본다. 칩 종류가 달라 대략적인 기준이다.

## 호스트 인터페이스
- NVMe over PCIe (PCIe Gen2 x8, Tiger4 컨트롤러)
- NVMe 블록 크기: 4096 Bytes

## 원본 펌웨어
- **GreedyFTL 3.0.0** (pure page-level mapping + greedy GC victim 선정 + LRU data buffer)
- 소스 위치: `C:\Users\user\Documents\GitHub\CosmosPlus_OpenSSD\CosmosPlus\OpenSSD\Micron_NAND_64GB\CosmosPlus_OpenSSD_Micron_8C2W_19.1\cosm-plus-sys.sdk\run-gftl3\src\`

## 개발 환경
- Dev PC(노트북, Windows): JTAG + UART(COM3, 115200 baud)로 보드 연결
- Host PC(Linux, 보드 1 호스트): PCIe로 연결, `/mnt/ssd`에 마운트해서 측정 (예전 기록: SSSLab-Com4, `/mnt/openssd`)

---
*작성: 2026-09-30, Claude Code 세션에서 소스코드+부팅로그 직접 대조 확인*
*갱신: 2026-11-16, 칩 부품 번호(FBGA 디코더)·데이터시트·판매 페이지·보드 사진·Hanyang 레포 확인, pSLC와 칩/다이 구성 추가*
*갱신: 2026-12-20, 낸드 모듈 교체(256Gb `NW657`), 2025.1 비트스트림, CE 설정, 데이터 검증 추가*
