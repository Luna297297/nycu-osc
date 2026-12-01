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
