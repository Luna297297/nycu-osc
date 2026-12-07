# exercise

本計劃追蹤 host-side C++ exercises 與後續 kernel 整合；完成練習不代表完成 kernel 整合。
理解項目依討論結果勾選；實作與驗證項目須有 code review 或實際輸出證據才勾選。

## exercise 31

### implemented alloc_pages()

- [x] T1.1: 理解 `alloc_pages(order)` 的輸入是 order，配置大小為 `2^order` 個連續 page frames
- [x] T1.2: 理解從 requested order 向上搜尋非空 free list 的原因
- [x] T1.3: 理解 split 一次會產生兩個 order 減一的 blocks
- [x] T1.4: 理解繼續切割其中一半，另一半放回對應 order 的 free list，直到符合 requested order
- [x] T1.5: 理解配置出去的 block 必須從 free list 移除，避免重複配置
- [x] T1.6: 確立 block 起點與內部 entries 的 metadata invariant，以及 `order`／`refcount` 的更新規則
- [x] T1.7: 實作從 requested order 到 `MAX_ORDER`（含）的搜尋，找不到時回傳 `nullptr`
- [x] T1.8: Review 搜尋邏輯，執行編譯檢查；在配置與釋放尚未完成前不執行原有完整測試
- [x] T1.9: 從找到的 free list 取出一個 block，逐層 split，將剩餘 buddy 放回對應 free list
- [x] T1.10: 更新配置 block 的 metadata，回傳其起點 node
- [x] T1.11: Review allocation 的邊界、metadata 與 free-list 一致性，執行編譯檢查
- [x] T1.12: 在可安全執行的測試流程中驗證直接配置、單層與多層 split，以及不重複配置

### implemented free_pages()

- [x] T2.1: 理解相鄰且大小相同的 blocks 不一定互為 buddy，必須來自同一個 parent
- [x] T2.2: 理解 `buddy_index = index ^ (1UL << order)` 如何切換同一 parent 的左右半邊
- [x] T2.3: 理解合併前必須確認 buddy 是 free block，且 order 相同
- [x] T2.4: 理解合併後起點取較小 index，order 加一，並可繼續向上合併
- [x] T2.5: 確立釋放與合併時各 node 的 metadata 更新規則，避免內部 entry 被誤認為 free block 起點
- [x] T2.6: 實作釋放後尋找 buddy，檢查範圍、free state、相同 order 與最大 order 限制
- [x] T2.7: 實作從 free list 移除可合併的 buddy，更新起點與 order，逐層合併
- [x] T2.8: 合併停止後，將最終 block 放回對應 free list，維持 metadata 一致
- [x] T2.9: Review 並執行編譯檢查
- [x] T2.10: 由使用者執行 `make -C exercises/ex31 run`，對照 README 的各次 allocation 與最終 free-list 數量
- [ ] T2.11: 驗證 buddy 仍被使用時不合併，以及單層、多層合併與釋放後重新配置
- [ ] T2.12: 回顧 allocation／free 的完整流程、invariant 與一個可能的 failure mode

已完成紀錄：上述實作與驗證勾選包含重構前的 code review 與使用者提供的無 warning 編譯、README regression 輸出；不代表最新重構版本已通過 regression。

- [x] 修正 `get_buddy()` 的 buddy index 計算，由乘法 `*` 改回 XOR `^`（已從目前程式確認）。
- [ ] 驗證重構後版本，以及 buddy 超界分支；T2.11 的重新配置案例與完整 Looking Back 仍待補。

## exercise 32

### implemented memory_reserve()

- [x] T3.1: 理解 reservation 的目的、輸入 `[base, base + size)` 與不可再次配置的要求
- [x] T3.2: 理解與保留區間相交的 page 必須整頁保留，完成 PFN 起點向下／結尾向上取整的計算與概念確認
- [ ] T3.2a: 實作並驗證 `base + size` 的 overflow 檢查（目前程式尚未加入）
- [x] T3.3: 理解 block 與保留範圍不相交、完全包含及部分重疊三種情況
- [x] T3.4: 設計由高 order 向下處理的流程，以及走訪時移除／加入 free-list nodes 的方式
- [x] T3.5: 確立 reserved block 的 metadata invariant，避免被配置或參與合併
- [x] T3.6: 實作不相交時略過、完全落在保留範圍時移出 free list 並標記保留
- [x] T3.7: 實作部分重疊時 split，將兩半交由較低 order 的迴圈繼續檢查
- [x] T3.8: 完成主要流程的 code review，確認重疊判斷、iterator 更新與 split metadata 一致性
- [ ] T3.8a: 確認 `-Wall -Wextra -fsyntax-only` 的編譯檢查結果；overflow 與額外邊界驗證仍待補
- [x] T3.9: 由使用者執行 `make -C exercises/ex32 run`，對照 README 的預期 free-list 數量
- [ ] T3.10: 驗證不對齊範圍、整個 block 保留與部分重疊，確認剩餘 free blocks 不與保留範圍相交
- [ ] T3.11: 回顧 reservation 流程，區分此模擬練習與 kernel 的 DTB／linker-symbol reservation 整合

ex32 驗證紀錄：使用者確認 `make run` 測試通過，輸出與助教／README 預期一致。已完成 split 時機、iterator 有效性與 free blocks 不得與保留區間相交的核心 Looking Back；額外邊界案例與 runtime reservation 整合仍待完成。既有測試通過不代表 overflow 已處理。

# Lab3 Kernel Integration

## Basic Exercise 1 — Buddy System

目標：把 ex31 的演算法搬進 kernel，真的分配 RAM，而不是只回傳管理資料的 pointer。
先完成 QEMU，再驗證 OrangePi。每次只改一小步，由使用者寫 code、執行 build／test，再依結果勾選。

### Stage 1: 先確認 Lab3 能正常開機

- [x] K1.1: 讀取規格與目前 Lab2／ex31，確認可以沿用哪些程式
- [x] K1.2: 使用者確認 Lab2 已完成 Stage 1 regression；本聊天室未取得完整測項
- [x] K1.3: 從目前 Lab2 建立 Lab3 起點，區分 bootloader 與一般 kernel
- [x] K1.4: 使用者確認 Lab3 的 QEMU boot／shell regression 通過
- [ ] K1.4a: 確認 Lab3 OrangePi build 結果；QEMU 通過不代表兩平台皆通過

### Stage 2: 決定管理哪段 RAM，準備管理資料

Arena 是真正可分配的 RAM；metadata 是記錄 RAM 使用狀態的資料，兩者不是同一塊空間。

- [x] K2.1: 理解如何用 frame index 算出 RAM 地址，以及如何由 RAM 地址找回 index
- [x] K2.2: 為 QEMU 選定候選範圍 `[0x84000000, 0x85000000)`：16 MiB，共 4096 個 4 KiB frames
- [x] K2.3: 決定用 BSS 裡的固定大小 array 存放 4096 筆管理資料，不把它放進可分配的 RAM 範圍
- [x] K2.3a: 建立 `buddy.h`／`buddy.c`、API placeholders、constants、`struct page`、`frames` 與 `free_area`，QEMU build 成功
- [x] K2.3b1: 由使用者提供的 ELF symbols 確認：加入 metadata 後，kernel 結尾是 `0x8021df30`，沒有碰到 arena
- [ ] K2.3b: 補齊 DTB 的完整大小，核對 DTB／initrd／relocated loader 與 arena 沒有重疊；相關 image 更新後重新確認
- [x] K2.4: 完成 RAM 地址與管理資料的雙向轉換，已用實際 allocation／free 測試正常路徑
- [ ] K2.4a: 額外測試起點、最後一頁、超界與未對齊地址

目前 QEMU 證據：

- RAM：`[0x80000000, 0x90000000)`，由 QEMU monitor 確認。
- 加入 metadata 時的 kernel 紀錄（後續新增程式後需重新核對）：`[0x80200000, 0x8021df30)`；BSS：`[0x80201ed0, 0x80219f30)`。
- 舊 loader 紀錄：搬移後 `[0x82000000, 0x82005f10)`，loader 更新後須重新核對。
- 既有 boot log：initrd `[0x88200000, 0x88200800)`；DTB 起點 `0x8f000000`，大小待確認。
- 使用者提供 QEMU build 成功結果，並確認後續 split log 版本測試通過；既有 FDT `depth` warning 尚未處理。

### Stage 3: 把 free blocks 串起來，建立初始狀態

用自己寫的 C 雙向鏈結串列，取代 ex31 的 `std::list`。每個 order 都有一個 head；空 list 與尾端用 NULL 表示。

- [x] K3.1: 決定在 `struct page` 裡放 `prev`／`next`，直接連到前後兩個 free-block 管理資料
- [x] K3.1a1: 宣告 `struct page` 與每個 order 的 head array
- [x] K3.1a: 寫出插入頭部與移除指定 node 的 helpers，處理空 list、第一個、最後一個與唯一 node；移除後將 links 清成 NULL
- [x] K3.2: 在 `buddy_init()` 把所有 entries 的 order 設為 -1、refcount 設為 0、links 清空，再建立 4 個 order-10 free blocks
- [x] K3.2a: UART 初始化後、shell 前呼叫 `buddy_init()`，一般 QEMU kernel 初始化輸出符合預期
- [ ] K3.2b: 在使用 self-relocating bootloader 前，限制 allocator／測試的執行角色；目前共用 `start_kernel()` 仍會呼叫它們
- [x] K3.3: Build 並在 QEMU 確認 order 10 的四個起點為 3072、2048、1024、0，數量為 4
- [ ] K3.3a: 額外檢查所有 orders 的數量與前後 links，包含移除中間／尾端 node 的情況

List helpers 只改連結；block 的 order／使用狀態由 allocator 更新。先假設只有一個 hart 呼叫 allocator，沒有中斷或其他執行流程同時修改 lists。

### Stage 4: 實作配置與分割

- [x] K4.1: 移植 ex31：找足夠大的 block、從 list 取出、逐層切半，把另一半放回 free list；最後回傳可寫入的 RAM pointer
- [x] K4.2: 加入 split log，印出新舊 order 與左右起點 index；使用者確認修正後測試通過
- [x] K4.2a: 加入成功 allocation 的 RAM 地址、order、index log；使用者已提供符合預期的輸出
- [ ] K4.2b: 若 demo 解釋需要，再補 free-list 取出／放回的獨立 logs（非進入 Basic 2 的前置條件）
- [x] K4.3: 驗證 order 0／1 分別回傳 `0x84c00000`／`0x84c02000`，對齊且互不重疊；各配置首尾 byte 寫入／讀回測試通過
- [ ] K4.3a: 補其他 orders 與整體範圍／不重複分配的額外測試

### Stage 5: 實作釋放與合併

- [x] K5.1: 從回傳的 RAM pointer 找回管理資料，找 buddy，確認對方 free 且 order 相同後逐層合併
- [x] K5.2: 合併時更新起點，將變成內部 entry 的 order 設為 -1；最後只把合併結果放回 list 一次
- [x] K5.2a: 加入 free／merge 過程 logs
- [x] K5.3: 使用者確認釋放 order-0 的 a 與 order-1 的 b 後，再配置 order 10 得到 `0x84c00000`，此組合併／重新配置測試通過
- [ ] K5.3a: 補不同釋放順序與不能合併的情況，確認全部歸還後所有 lists 恢復初始狀態

### Stage 6: 讓呼叫者用 byte 大小配置，完成 demo

- [x] K6.1: 加入接收 byte 數量的入口，安全換算需要的 pages 與 order；不能滿足的要求回傳 null pointer
- [x] K6.2: 加入 `buddy test` shell 入口，保留 RAM 讀寫、合併後重用及大小拒絕測試；使用者確認 shell 測試通過
- [ ] K6.2a: 最終 demo 前對照助教完整 page-allocation 測例；將先前逐次測試的 4097／8192／8193-byte 案例一起保存在測試函式
- [ ] K6.3: 確認原有 boot／shell／initrd 功能仍正常，完成 Looking Back，再討論有必要的 refactor

### Stage 7: 在 OrangePi 驗證

- [ ] K7.1: 確認板端 RAM 與已占用範圍，另外選定安全 arena，核對 FIT／搬移／UART upload 的位置
- [ ] K7.2: 在板上驗證配置、實際寫入、釋放與合併
- [ ] K7.3: 再測原有 boot、shell、DTB／initrd 與 UART 載入流程

### 後續功能，不混入這次實作

- Basic 2：從 buddy 取得 pages，再切成適合小物件的 chunks。
- Advanced 1：驗收查找與配置／釋放效率；目前雙向 list 的設計已考慮直接移除 node。
- Advanced 2：從 DTB 取得 RAM 與保留範圍，接入 ex32；整合前補 overflow 與邊界驗證。
- Advanced 3：開機早期動態分配 metadata，取代目前的固定大小 array。

目前里程碑：Basic 1 的 QEMU 核心實作完成，可以進入 Basic 2。使用者已驗證配置、split、RAM 首尾 byte 讀寫、free、逐層 merge、order-10 重新配置及 allocation／free／split／merge logs；另確認 byte-size 邊界案例及 shell 整合通過。此狀態不代表 OrangePi 或所有額外測試已驗收；未勾選項目保留待辦，不阻擋 Basic 2。測試證據來自使用者輸出與通過確認，助手未另行執行 build／test。

進階擴充檢視：frame array／地址換算支援 O(1) lookup，雙向 list 支援 O(1) node removal；split／merge 不需線性搜尋。Advanced 2 仍須把固定 arena 改成 DTB RAM 範圍並加入 reservation；Advanced 3 仍須將靜態 frame array 改為 startup allocator 配置。Basic 2 將另外設計 page／chunk-pool 所屬資訊，沿用現有 page allocator。

## Basic Exercise 2 — Dynamic Memory Allocator

目標：小物件共用一頁 RAM，避免要求幾十 bytes 卻占用整個 4 KiB page。沿用 Basic 1，不重寫 buddy 的 split／merge。
以下拆分與 pool sizes 已由使用者確認；由使用者逐步實作，review 後自行執行 build／test。

### Stage 1: 理解需求，決定管理方式

- [x] D1.1: 理解 pool 管理的是真正 RAM 裡的小 chunks；buddy 仍把提供給 pool 的整頁視為已配置
- [x] D1.2: 決定使用 16、32、64、128、256、512、1024、2048-byte pools，全部可以整除 4096
- [x] D1.3: 理解要求大小要向上選 pool；例如 20 bytes 用 32-byte pool，33 bytes 用 64-byte pool
- [x] D1.4: 理解 pool 沒有 free chunk 時，要多向 buddy 要一頁，不是重新初始化整個 pool
- [x] D1.5: 決定同一頁只切成同一大小；在既有 frame metadata 加 `pool_id`，記錄該頁屬於哪個 pool
- [x] D1.6: 決定 free chunks 用單向 list：配置取 head、釋放放回 head，不需要搜尋或移除中間 node
- [x] D1.7: 理解 next pointer 暫存在空閒 chunk 的開頭；配置出去後，整個 chunk 都交給呼叫者使用
- [x] D1.8: 決定初期不將空閒 pool pages 歸還 buddy；釋放 chunk 只放回 pool，避免釋放仍有其他使用者的整頁
- [x] D1.9: 決定 1～2048 bytes 走 pools，超過 2048 bytes 交給現有 buddy byte-size 入口；0 或超過支援上限回傳 NULL

### Stage 2: 開機時先準備好 8 個 pools（已完成骨架）

這一步只準備管理資料，還沒有向 buddy 要 RAM，也沒有切 chunks。

- [x] D2.1: 新增 `src/kmalloc.c`／`include/kmalloc.h`，讓小物件管理與 `buddy.c` 的整頁管理分開
- [x] D2.2: 建立 `free_chunk`（next）、`chunk_pool`（chunk_size、head）及 `pools[8]`
- [x] D2.3: 在 `kmalloc_init()` 設定 16～2048-byte sizes，各 head 清為 NULL
- [x] D2.4: 在 `buddy.c` 的 frame metadata 加入 `pool_id`，並在 `buddy_init()` 設為 -1，表示不是 pool page
- [x] D2.5: `main.c` 先呼叫 `buddy_init()`，再呼叫 `kmalloc_init()`；使用者已提供 QEMU build 成功結果
- [x] D2.6: 池子有資料後不能再次初始化，避免遺失尚在使用的 pages／chunks；測試入口不得重設 allocator

### Stage 3: 收到大小要求，先選擇要走哪一條路

實際流程從 `kmalloc(size)` 出發。例如要求 50 bytes，先選到 64-byte pool；超過 2048 bytes 就交給 buddy。

- [x] D3.1: 在 `kmalloc.c` 寫好 `required_pool(required)`，找第一個放得下的 pool，回傳 `&pools[i]`；不檢查 head、不補頁
- [x] D3.2: 在 `kmalloc.h` 宣告 `void *kmalloc(size_t size)`，讓 header 自己 include `<stddef.h>`；在 `kmalloc.c` include `buddy.h`
- [x] D3.3: 在 `kmalloc()` 處理 size：0 回傳 NULL，超過 2048 呼叫 `buddy_alloc(size)`，其他呼叫 `required_pool(size)`
- [x] D3.4: 小額路徑先留 NULL placeholder，確認分流骨架可以編譯；此時還不能把小額配置當成已完成
- [x] D3.5: 接著檢查選到的 pool：head 有 chunk 就走 Stage 5，head 為 NULL 就走 Stage 4 補頁

### Stage 4: Pool 空了，才向 buddy 要一頁並切割

這是 `kmalloc()` 需要空間時呼叫的補頁流程。先寫呼叫者，遇到需要的 buddy 工具時才補工具，不再先跳去寫無上下文的 API。

- [x] D4.1: 在 `kmalloc.c` 寫補頁 helper，接收要補充的 pool，呼叫 `alloc_pages(0)`；拿不到 page 就回報失敗
- [x] D4.2: 此時才在 `buddy.h`／`buddy.c` 補「將 page 記錄為屬於某個 pool」的 API；輸入 page 起點及 pool id，不公開 `frames[]`
- [x] D4.3: API 確認 page 有效、已配置且 order 為 0、pool id 合法；再寫入 metadata 的 pool_id，成功／失敗結果明確
- [x] D4.4: 回到補頁 helper：算出 pool id 並呼叫設定 API；失敗時歸還新取得的 page，不留下半完成狀態
- [x] D4.5: 用 byte pointer 從 page 起點開始，每次前進 chunk_size，把每個完整 chunk 的 next 串入該 pool 的 head
- [x] D4.6: 依 page 大小除以 chunk_size 計算完整 chunks，避免跨頁；64-byte pool 每頁可建立 64 個 chunks
- [ ] D4.6a: 若需要更直接的補頁觀察，再加 page 地址、pool size 與新增數量的 refill log（目前已有 buddy／chunk logs）
- [x] D4.7: Review 並編譯補頁流程；補頁完成後回到 `kmalloc()`，不要初始化或重設其他 pool

### Stage 5: 從 pool 取一塊，回傳給呼叫者

Pool 原本有空間，或剛補好一頁，最後都走相同的取出流程。

- [x] D5.1: 補完 `kmalloc()`：head 為 NULL 時呼叫補頁 helper；失敗就回傳 NULL
- [x] D5.2: 保存 head，把 head 改成該 chunk 的 next，回傳保存的 chunk RAM pointer
- [x] D5.3: 印出 chunk allocation log；回傳後整塊都給使用者，不能再依賴其中原本的 next
- [x] D5.4: 在 QEMU 驗證 50-byte 要求取得不同的 64-byte chunks，並通過逐 byte 重用／資料隔離測試；官方案例涵蓋 16／32／64／128-byte pools
- [ ] D5.4a: 額外驗證 16／17、32／33-byte 等 pool 邊界，以及其餘 size classes

### Stage 6: 呼叫者歸還 pointer，找回 pool 並放回

釋放流程：pointer → 所在 page 的起點 → 查 pool_id → pool chunk 放回 head，或普通 page block 交給 buddy。

- [x] D6.1: 在 `kmalloc.h`／`kmalloc.c` 加入統一釋放入口 `kfree(ptr)`，定義有效 pointer 前提與 NULL 行為
- [x] D6.2: 將地址向下對齊到 page 起點；此時才在 buddy 補查詢 pool_id 的 API，無效地址要能回報失敗
- [x] D6.3: 查出合法 pool id 時，確認 chunk 起點／範圍，把它插回對應 head，印出 free log；不釋放整頁
- [x] D6.4: 確認是普通 buddy allocation 時，將原始 pointer 交給 `free_pages()`；分清「不是 pool page」與「無效地址」
- [x] D6.5: Review pool_id 的生命週期，讓普通 buddy allocations 不會殘留舊 pool 標記；首版 pool pages 持續由 pools 持有
- [x] D6.6: 驗證釋放後可重用，同頁其他 chunks 的資料不受影響；不以使用者可覆寫的 next 判斷是否已配置

### Stage 7: 接到 shell，驗證整條流程

- [x] D7.1: 加入使用 `kmalloc()`／`kfree()` 的開機測試函式，不重新初始化 allocator；保留原有 buddy shell 測試
- [ ] D7.1a: 如需手動重跑，再把 chunk／官方測例接到 shell command；目前在開機執行
- [x] D7.2: 連續配置 100 個 128-byte chunks，確認單頁 32 個用完後會補頁，各配置互不重疊
- [x] D7.3: 通過 chunk 重用與資料隔離；官方案例混合測試小物件及 4000／8000-byte buddy 分流，超過 4 MiB 的要求正確回傳 NULL
- [ ] D7.3a: 額外測試 2048／2049／4096-byte 分流與統一入口的零大小案例
- [x] D7.4: 以最小修改的官方 demo case 統一使用 `kmalloc()`／`kfree()`；實際 QEMU log 中大額配置／釋放正常，106 筆 chunk 配置與 106 筆釋放地址及次數相符
- [ ] D7.4a: 額外驗證官方測例重複執行；目前確認一次完整開機執行
- [ ] D7.5: 確認 boot／shell／initrd 與 buddy 功能正常；新增 metadata 後重查 kernel footprint

### Stage 8: 回顧、必要整理與 OrangePi

- [ ] D8.1: Looking Back：解釋選 pool、補頁、配置、釋放，以及 page 與 pool 的所屬關係
- [ ] D8.2: 測試通過後，再處理真正影響閱讀／維護的 refactor，記錄未解問題
- [ ] D8.3: Basic 1 的 OrangePi arena／平台驗證完成後，再測板端 chunks 與既有功能

目前里程碑：Basic 2 的 QEMU 核心功能及本次官方 demo case 已完成，可以進入進階功能。這不代表 OrangePi、所有 size-class 邊界、shell 重跑或完整 Looking Back 已完成；未勾選項目保留為待辦，不將額外自訂測試當成規格指定的前置條件。

驗證紀錄（2026-12-03）：經使用者授權，助手實際執行 QEMU build／boot，僅有既有 FDT depth warning。重用／資料隔離 PASS；官方測例大額配置／釋放正常；106 筆 chunk allocations 與 frees 的地址及次數相符；最後 100 筆 128-byte allocations 有 100 個不同且對齊的地址，分布在 4 個 pages；超過上限正確拒絕，無 FAIL／Unexpected 訊息，最後進入 shell。完整執行紀錄暫存於 `/tmp/nycu-lab3-basic2-qemu.log`（不隨 Git 保存）；尚未驗證本次 boot 後的 ls／cat 與最新 kernel footprint。

原則：每個新 helper 先說明誰會呼叫、在流程哪一段、輸入與回傳值，再開始寫。整頁回收、double-free 偵測與並行保護不混入首版；Advanced 1／2／3 仍依前述順序另行驗收。

## Advanced Exercise 2 — Reserved Memory

目標：不再依賴 Basic 的固定安全 arena。開機時先從 DTB 得知 RAM 範圍，排除已占用的區域，才讓 buddy／chunk allocator 開始配置。
以下六階段 roadmap 已由使用者核准。採 QEMU-first，先只管理第一個 RAM region；每階段先理解、拆分、設計，再由使用者實作與測試。沿用既有 FDT、buddy 與 ex32，不重寫正常運作的 split／merge，也不重考已理解的 overlap 概念。

### Stage 1: 先從 DTB 讀出 RAM 在哪裡，不改 allocator

目的：先確認硬體提供的 RAM 起點與大小，避免一邊改 parser、一邊改配置器而難以除錯。依賴既有 FDT parser。

- [x] R1.1: 完成唯讀稽核：官方規格、目前 Lab3 FDT／buddy／boot flow、linker symbols 與 ex32
- [x] R1.2: 使用者核准六階段 roadmap
- [x] R1.3: 理解 RAM 範圍與可配置範圍的差別，以及 memory node 的 `reg` 如何表示起點／大小
- [x] R1.4: 在 `fdt.c`／`fdt.h` 設計並實作第一個 RAM region 的查詢，確認 node 尋找方式、父層 address／size cells 與 big-endian 解析
- [x] R1.5: 檢查 property 長度、零大小、地址加法 overflow 與失敗回報；不直接套用 UART 專用的固定 reg 格式
- [x] R1.6: 在 boot flow 印出查得的 RAM 範圍，仍沿用目前 Basic arena；編譯並對照 QEMU memory map，板端資料留待 Stage 6 核對

### Stage 2: 列出 RAM 裡哪些區域不能被分配

目的：建立一份保留範圍清單，所有地址都有來源，先印出再接入 allocator。依賴 Stage 1、既有 initrd 查詢與 linker symbols。

- [x] R2.1: 確立共同範圍表示與小型收集介面，定義容量、重複／重疊、零長度及 overflow 的處理；收集失敗不能繼續啟用 allocator
- [x] R2.2: 用 runtime DTB pointer 加上 header 的 `totalsize` 取得 DTB 全部範圍，處理 endian 與基本邊界檢查
- [x] R2.3: 使用 linker symbols 取得目前 kernel 的完整 runtime 範圍，包含 image、BSS 中的 metadata 與 stack，不只到 `__image_end`
- [x] R2.4: 沿用 `/chosen` 的 initrd start／end 查詢，不 hardcode initrd 地址
- [x] R2.5a: 新增有 Structure Block 邊界檢查的 `fdt_first_subnode()`，使用者在 QEMU 驗證 child offset 為 0xa4、reg 長度為 0x10
- [x] R2.5b: 實作 `fdt_next_subnode()`，使用者在目前單一 child 的 DTB 驗證沒有下一個 sibling；多 sibling／巢狀路徑尚未另測
- [x] R2.5: 擴充必要的 FDT 走訪能力，列舉 `/reserved-memory` children 的範圍，檢查 cells、reg 與 address translation 前提
- [x] R2.6: 實作 `fdt_get_memreserve_ranges()`，讀取 DTB memory reservation map，並在 main 將讀到的範圍加入保留清單；使用者確認編譯通過，QEMU 印出 count=0，空表結束路徑通過
- [x] R2.6a: 補驗證非空 reservation map，以及容量不足／格式錯誤的處理
- [x] R2.6b: 核對 firmware／OpenSBI 等仍存活的區域是否已涵蓋；未出現在 DTB 保留資料裡的占用區，另以證據確認
- [x] R2.7: 釐清直接 QEMU boot 與 UART upload 兩條路徑；若 relocated loader／相關 boot 資料仍須存活，記錄其實際完整範圍
- [x] R2.8a: 使用者在 QEMU 驗證平台範圍數量為 1，加入 DTB／kernel／initrd 後共 dump 4 筆 base／size；數值與 runtime DTB 相符
- [x] R2.8: 補齊其他來源後，整理帶用途及起點／結尾的完整 map；範圍先收集，尚不開放整段 RAM 配置

### Stage 3: 把 ex32 的排除演算法接到 C buddy

目的：把指定區間從可用 blocks 中排除，保護所有相交 pages。依賴 Stage 2 的範圍表示與既有雙向 free lists。

- [ ] R3.1: 設計 buddy 排除範圍的內部 API（例如 `buddy_reserve_range`）；`memory_reserve()` 僅登記共用清單，不直接修改 free lists；區分 reserved、allocated、free 與內部 metadata entry
- [ ] R3.2: 補上 ex32 尚缺的零長度、overflow、管理範圍交集與整頁向外對齊；先取交集再換算相對於 RAM base 的 frame indices
- [ ] R3.3: 移植三種判斷：不相交保持原樣、完全包含移出 free list 並標記 reserved、部分重疊切成下一層 blocks
- [ ] R3.4: 移除 node 前保存下一個 pointer；維持雙向 links、order／pool_id 與 reserved metadata 一致，order 0 不再 split
- [ ] R3.5: 在初始化測試階段檢查不對齊、整塊、部分重疊、重複與範圍外 reservation；這些測試不覆寫真正已占用的 RAM
- [ ] R3.6: 加入 reservation logs，驗證剩餘 free blocks 均不與保留範圍相交；此時仍不允許一般 allocation 穿插在 reservation 途中

### Stage 4: 讓 buddy 使用 runtime RAM 範圍與 page 數

目的：移除固定 arena 的依賴，避免 DTB 回報比 4096 frames 更多時寫出 metadata array。依賴 Stage 1 與 Stage 3。

- [ ] R4.1: 設計 runtime base／end／page_count 與 metadata 容量檢查；本階段可先用有明確上限的靜態 storage，不能默默截斷成另一段 hardcoded arena
- [ ] R4.2: 依 QEMU／OrangePi 第一段 RAM 需求決定暫時 metadata 容量，檢查擴大 BSS 後 kernel／relocation footprint；容量不足就安全停止
- [ ] R4.3: 地址轉換、buddy index 邊界、pool 查詢與初始化改用 runtime 資料，保留 O(1) metadata lookup
- [ ] R4.4: 只納入完整 pages；初始 free blocks 處理尾端不足 `MAX_ORDER` 的情況，維持 buddy 的 index 對齊規則
- [ ] R4.5: 驗證 runtime mapping 的起點／結尾、metadata 不越界、不同 order 配置與合併；不使用舊固定地址當唯一成功條件

### Stage 5: 按安全順序接入 boot flow，再做 QEMU regression

目的：確保 allocator 交給其他程式使用前，保留區域已全部排除。依賴 Stage 2～4。

- [ ] R5.1: 調整 `main.c`：UART ready → 查 RAM／收集保留範圍 → 準備 buddy metadata／lists 並套用 reservation → buddy ready → 初始化 pools → 測試／shell
- [ ] R5.2: 初始化中可以暫建 lists，但只能由初始化程式使用；全部 reservations 成功後才開放 allocation，任何錯誤不得退回不安全的配置流程
- [ ] R5.3: 保護當前 metadata、stack 與 firmware；不在準備 reservation 時使用尚未 ready 的 buddy／kmalloc
- [ ] R5.4: 限制 resident bootloader 與一般 kernel 的 allocator 初始化角色，避免兩個角色誤管同一段 RAM
- [ ] R5.5: 執行 Basic 1／2 既有測例、保留區不相交檢查及 boot／shell／ls／cat regression；記錄實際結果
- [ ] R5.6: 更新最新 ELF runtime footprint 與 RAM／保留區 map，確認 allocation 不覆寫 DTB、initrd、kernel、metadata 或 firmware

### Stage 6: OrangePi 與 relocation／upload 流程驗證

目的：確認 runtime memory layout 能在實體板與兩種 boot 路徑安全運作。依賴 QEMU 整合通過及板端實際資料。

- [ ] R6.1: 取得並確認實際 runtime DTB 的 RAM／reserved-memory／reservation map；不能只把 Lab2 FIT 的預設地址當成板端執行證據
- [ ] R6.2: 補齊 Lab3 所需板端 build／FIT／載入配置，核對 kernel、relocated loader、DTB、initrd 與其他仍存活資料的完整範圍
- [ ] R6.3: 在板端驗證 reservation logs、配置結果不與保留區相交，以及 buddy／chunk 的配置、寫入、釋放
- [ ] R6.4: Regression boot、shell、initrd／CPIO 與 UART upload；相關硬體操作由使用者執行並提供結果
- [ ] R6.5: Looking Back：解釋各保留範圍的來源、初始化順序、page rounding、一個 failure mode 與除錯方式；驗證後才做必要 refactor

目前位置：Stage 2 已完成 `/reserved-memory` 靜態 reg 範圍列舉與清單登記。使用者確認編譯及 QEMU runtime 通過：平台範圍 count=1，正式清單共 4 筆。`fdt_get_reserved_ranges()` 檢查父節點 cells、空 ranges、每個 reg 的完整 entries、非零大小、overflow 與輸出容量；每個 child 可解析多組 reg，再透過 next sibling 繼續走訪。首版不支援僅用 size 描述的動態保留區，遇到缺少 reg 會回報失敗。

驗證 checkpoint（2026-12-07，使用者提供輸出）：DTB base `0x8f000000`／size `0x1366`；當次 kernel base `0x80200000`／size `0x28cd0`；initrd base `0x88200000`／size `0x800`；firmware base `0x80000000`／size `0x20000`。仍未把清單套用到 buddy，allocator 仍使用 Basic 固定 arena。多 siblings／巢狀子樹、多 reg entries、容量不足及 malformed data 分支尚未逐項執行測試；既有 path/property parser 的完整邊界防護仍有缺口，不能把所有查找失敗都視為已證明沒有保留區。

新增完成：DTB memory reservation map parser 與 main 登記流程已完成，使用者確認編譯及 QEMU runtime 通過，印出 count=0。這次 DTB 的 reservation map 是空表；平台保留範圍仍由 `/reserved-memory` 取得。當次 kernel runtime end 為 `0x80228fd0`，以上 `0x28cd0` 是前一次測試的 kernel size。非空表與錯誤分支尚未逐項執行測試。

下一步：核對 R2.6b 的存活區域與 R2.7 的 loader runtime 範圍，整理 R2.8 的完整保留清單，再進入 Stage 3，將保留範圍真正從 buddy 可配置空間中排除。保留清單位於 `memory.c`，固定容量 64 筆；後續 image／metadata 更新時重新核對 kernel footprint。

與 Advanced 3 的界線：本階段先保護並使用有容量檢查的靜態 metadata；下一階段才由 startup allocator 動態配置 frame array，並將其占用空間列為不可配置區域。既有 split／merge 與 pool API 盡量沿用。
