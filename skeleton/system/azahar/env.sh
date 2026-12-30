# mono3DS RGDS - 実機計測基準 (2026-12-23)
# 20261222-151532-365: Mario 78.50%, Kirby 100.13%, FE OP 85.78%
# PICA描画準備の並列化・通常速度計測用。詳細計測OFF。
# 各設定は一度だけ定義する。比較時は対象項目だけ変更する。

# --- 基本・ハードウェア・音声 ---
# 描画バックエンド。vulkan=Vulkan（対応ビルドが必要）、gles=OpenGL ES。
export AZAHAR_GRAPHICS_API=vulkan
# Vulkanドライバー。system=システム標準、malisx2=同梱Maliドライバー。
export AZAHAR_VULKAN_DRIVER=malisx2
# malisx2ドライバーの配置先。ドライバー一式がある絶対パスを指定。
export AZAHAR_MALISX2_DIR=/mnt/sdcard/malisx2/0.7.1
# ゲストCPUクロックの倍率（%）。整数5〜400、100=標準。
export AZAHAR_CPU_CLOCK_PERCENT=100
# 0=旧3DSのハードウェア構成、1=New 3DSの構成。
export AZAHAR_IS_NEW_3DS=0
# エミュレーションスレッドのCPU固定先。未設定で固定なし、RK3568ではCPU ID 0〜3。
export AZAHAR_EMU_CPU=3
# 音声出力先。sdl2=SDL2、openal=OpenAL（対応ビルド）、null=出力なし。
export AZAHAR_AUDIO_SINK=sdl2
# SDL2フックでの起動時音量。整数0〜100（%）。1は1%、0は無音。
export AZAHAR_AUDIO_VOLUME=1
# 音声タイムストレッチ。0=無効、1=有効。処理落ち時の音切れを抑える。
export AZAHAR_AUDIO_STRETCH=1
# SDL入力のポーリング間隔。0=追加ポーリングなし、2・4=間隔（ms）。
export AZAHAR_INPUT_POLL_MS=4
# HIDモーションセンサー処理。0=通常、1=無効化。
export AZAHAR_HID_MOTION_OFF=1
# バッテリー情報のキャッシュ時間（ms）。0=無効、正の整数=保持時間。
export AZAHAR_BATTERY_CACHE_MS=2000

# --- CPU / ARM64 JIT / Fastmem ---
# ARMゲストのネイティブ実行。0=無効、1=基本モード、2=分岐を含む拡張モード。
export AZAHAR_NCE=0
# JITの定数伝播を停止。0=最適化を使用、1=停止。
export AZAHAR_JIT_DISABLE_CONST_PROP=0
# JITのレジスタGet/Set最適化を停止。0=最適化を使用、1=停止。
export AZAHAR_JIT_DISABLE_GET_SET=0
# 同一ページテーブルでのJIT切り替えを簡略化。0=無効、1=有効。
export AZAHAR_JIT_SAME_PAGE_TABLE_FASTPATH=1
# ARM64 JITで条件付き分岐・MOVを同じブロック内にまとめる。0=無効、1=有効。
export AZAHAR_JIT_COND_BLOCKS=1
# ARM64 JITのブロック検索を表引きで高速化。0=無効、1=有効。
export AZAHAR_JIT_FAST_DISPATCH=1
# ARM64 JITのリターンスタック操作を並べ替える。0=無効、1=有効。
export AZAHAR_JIT_RSB_SCHEDULED=1
# 単一エミュレーションスレッドの排他モニター最適化。
export AZAHAR_JIT_SINGLE_THREAD_MONITOR=1
# ゲスト汎用レジスタをホストレジスタに保持。
export AZAHAR_JIT_PIN_REGISTERS=1
# ゲストFPレジスタをホストレジスタに保持。
export AZAHAR_JIT_PIN_FP_REGISTERS=1
# ARM64 JITの高速メモリアクセス。0=無効、1=対応環境で有効化を試みる。
export AZAHAR_ARM64_FASTMEM=1
# 4GiB整列の高速メモリ予約。
export AZAHAR_ARM64_FASTMEM_ALIGNED=1
# 読み取り専用FCRAMの直接読み込み。
export AZAHAR_ARM64_FASTMEM_READONLY=1
# DSP RAMの直接マッピング。
export AZAHAR_ARM64_FASTMEM_DSP=1
# カーネル共有ページを直接マッピング。
export AZAHAR_ARM64_FASTMEM_SHARED_PAGES=1
# GPU入力のclean FCRAMを読み取り専用Fastmem化。PICA_ASYNC_UPLOADS=0が必要。
export AZAHAR_ARM64_FASTMEM_CLEAN_GPU=1
# ARM64直接変換JIT。
export AZAHAR_JIT_DIRECT=1
# 直接変換の入口表。
export AZAHAR_JIT_DIRECT_ENTRY_TABLES=1
# 直接変換の低速メモリアクセス時の退避を縮小。
export AZAHAR_JIT_DIRECT_COMPACT_ACCESS=1
# 構造体の固定オフセットをX18に保持。0=無効、0x30c=現行基準。
export AZAHAR_JIT_DIRECT_EXTRA_BASE=0x30c
# 直接ARM変換のループ分岐を短縮。0=無効、1=有効。
export AZAHAR_JIT_DIRECT_DEFER_LOOP_COMPARE=1
# ページ権限表をX6に保持しチェック付きアクセスを短縮。+20固定ベースを置換。
export AZAHAR_JIT_DIRECT_PIN_ACCESS_TABLE=1

# --- 表示・フレーム制御 ---
# ハードウェアシェーダーを使用。0=無効、1=有効。
export AZAHAR_HW_SHADER=1
# 映像出力の垂直同期。0=無効、1=有効。
export AZAHAR_VSYNC=0
# 対象場面で立体視の右目向け描画・転送を省略。0=無効、1=有効。
export AZAHAR_DISABLE_RIGHT_EYE=1
# ゲーム画面の更新がない回の再表示を省略。0=無効、1=有効。
export AZAHAR_SKIP_DUPLICATE_FRAMES=1
# 上画面VBlank通知の固定分周。1=毎回、2=隔回。
export AZAHAR_GSP_PDC0_DIVISOR=1
# 下画面の通常の表示分周。1=毎回表示可能、2=2フレームごと。対応する分離画面構成が必要。
export AZAHAR_VK_BOTTOM_DIVISOR=2
# 下画面の変更を追跡し、必要な更新を表示。0=無効、1=有効。対応する分離画面構成が必要。
export AZAHAR_VK_BOTTOM_ADAPTIVE=1
# GPU完了待ちまでの先行ゲームフレーム数。1=従来、2=追加の並行実行。
export AZAHAR_VK_FRAMES_AHEAD=2
# Y2R色変換をワーカーで実行。
export AZAHAR_Y2R_ASYNC=1
# 非同期Y2RのARM64 NEON色変換。
export AZAHAR_Y2R_NEON=1

# --- Vulkan描画・シェーダー・キャッシュ ---
# シェーダーのディスクキャッシュ。0=無効、1=有効。
export AZAHAR_DISK_SHADER_CACHE=1
# Vulkanシェーダーの非同期コンパイル。0=無効、1=有効。
export AZAHAR_VK_ASYNC_SHADERS=1
# 対象のARM GPU向けSPIR-VシェーダーでTEV演算の精度制約を緩和。0=無効、1=有効。
export AZAHAR_VK_RELAXED_TEV=1
# 条件を満たすZバッファ描画で深度変換をビューポートへ移す。0=無効、1=有効。
export AZAHAR_VK_VIEWPORT_DEPTH=1
# Vulkanのライティング処理最適化。
export AZAHAR_VK_LIGHT_OPTIMIZATION=1
# シェーダーの乗算を厳密に再現。0=無効、1=有効。
export AZAHAR_ACCURATE_MUL=0
# 一致するフレームバッファの検索結果を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_FRAMEBUFFER_LOOKUP=1
# 一致する有効なフレームバッファの検索・検証を省略。REUSE_FRAMEBUFFER_LOOKUP=1が必要。
export AZAHAR_VK_REUSE_FRAMEBUFFER_VALIDATE=1
# Azahar-nano由来のstride alias読み戻し省略。0=無効、1=有効。
export AZAHAR_VK_REUSE_STRIDE_ALIAS=1
# 描画範囲を学習してVulkan描画パスを再利用。
export AZAHAR_VK_WIDE_PASS=1
# クリアを後続のVulkan描画パスに統合。
export AZAHAR_VK_FOLD_CLEARS=1
# dirty pageの高速否定判定。
export AZAHAR_VK_FLUSH_FAST_NEG=1
# 描画時の同一領域の無効化を再利用。
export AZAHAR_VK_DRAW_INVALIDATE_REUSE=1
# GPU内でdirtyタイルをコピー。
export AZAHAR_VK_COPY_DIRTY_TILES=1
# 異なる行幅のdirtyタイルをGPU内でコピー。
export AZAHAR_VK_COPY_DIRTY_TILE_RELAYOUT=1
# RGBA8→D24をGPU内で変換し読み戻しを削減。
export AZAHAR_VK_REPACK_RGBA8_D24=1
# RGBA4→RGBA8をGPU内で変換し読み戻しを削減。
export AZAHAR_VK_REPACK_RGBA4_RGBA8=1
# 一致するVulkanパイプラインの検索結果を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_PIPELINE_LOOKUP=1
# 描画用Vulkanディスクリプタを条件付きで再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_DRAW_DESCRIPTORS=1
# 一致するテクスチャバインドを再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_TEXTURE_BINDINGS=1
# 一致する頂点・インデックスバインドを再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_VERTEX_BINDINGS=1
# 条件が一致する直前のテクスチャ・ユーティリティのバインド準備を省略。0=無効、1=有効。
export AZAHAR_VK_REUSE_BINDING_PREPARATION=1
# Vulkanの頂点・フラグメントシェーダー選択を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_SHADER_SELECTION=1

# --- 起動・ステートロード ---
# Vulkanアップロードバッファを128 MiBで起動し、512 MiBへ非同期拡張。0=無効、1=有効。
export AZAHAR_VK_ASYNC_UPLOAD_EXPAND=1
# ステートロード時にVulkanレンダラーとステージングバッファを再利用。0=無効、1=有効。
export AZAHAR_STATE_REUSE_RENDERER=1

# --- 速度計測・診断 ---
# 速度・ゲームFPSを定期出力。性能比較基準では1、通常プレイで不要なら0。
export AZAHAR_PERF=1
# フレームごとの詳細性能ログ。0=無効、1=有効。
export AZAHAR_PERF_DETAIL=0
# 区間プロファイル。通常プレイと速度比較では0。
export AZAHAR_PROFILE=0
# CPU律速の独立計測。0=OFF、1=計測、2=JIT遅延、3=GSP遅延。
# CPU負荷の比較テストを実行。0=無効。
export AZAHAR_CPU_TEST=0
# 遅延モードでの1システムフレーム当たりCPU時間（µs）。
export AZAHAR_CPU_TEST_DELAY_US=1000
# 主スレッドのハードウェアPMU。権限・非対応時は利用可能な計測のみ。
export AZAHAR_CPU_TEST_PMU=0
# 詳細区間のサンプル間隔（件数）。0=無効、1〜65536の2のべき乗。PROFILE=1が必要。
export AZAHAR_PROFILE_DETAIL_SAMPLE=0
# フレーム時間の記録を有効化。0=無効、1=有効。
export AZAHAR_RECORD_FRAME_TIMES=0
# 対応ランチャーでRunLoopのperf記録を取得。0=無効、1=有効。
export AZAHAR_RECORD_RUNLOOP_PERF=0
# フレーム時間CSVにゲスト時刻とゲーム描画数を追加。0=無効、1=有効。
export AZAHAR_RECORD_FRAME_METRICS=0
# コアログの出力レベル。*:Info は全カテゴリで Info 以上。
export AZAHAR_LOG_FILTER="*:Info"
# クラッシュ時の故障アドレス・スレッド・実行領域を記録。0=無効、1=有効。
export AZAHAR_CRASH_DIAGNOSTICS=0
# RGDSフックによるハードウェア診断。0=無効、1=有効。
export AZAHAR_HW_PROBE=0
# ARM64メモリアクセスの起動時比較ベンチマーク。0=無効、1=有効。
export AZAHAR_BENCH_FASTMEM=0
# JITのコンパイル・コードキャッシュ診断。0=無効、1=有効。
export AZAHAR_JIT_DIAGNOSTICS=0

# --- CPU / JIT / メモリプロファイル ---
# RGDS区間プロファイラでCPU時間も計測。0=無効、1=有効。PROFILE=1が必要。
export AZAHAR_PROFILE_CPU=0
# 高速メモリアクセス経路の診断集計。0=無効、1=有効。
export AZAHAR_PROFILE_FASTMEM=0
# ARM64直接変換の成功・拒否とJIT実行入口を計測。FASTMEM計測は0にする。
export AZAHAR_PROFILE_JIT_DIRECT=0
# ホストPC採取。0=OFF、1=JIT生成命令、2=native専用。
export AZAHAR_PROFILE_JIT_HOST_PC=0
# 32bit排他アクセス計測。0=OFF、1=成功率、2=通常RAM候補率。
export AZAHAR_PROFILE_EXCLUSIVE=0
# 通常RAMのLDREX/STREXを直接処理。0=従来経路、1=有効。
export AZAHAR_JIT_DIRECT_EXCLUSIVE=1
export AZAHAR_JIT_INLINE_EXCLUSIVE=1
# JIT実行入口のゲストPCをサンプリング。0=無効、1=有効。
export AZAHAR_PROFILE_GUEST_PC=0
# フレーム単位のJITコンパイル数・時間を出力。0=無効、1=有効。
export AZAHAR_PROFILE_JIT_FRAME=0
# メモリアクセスのサンプル間隔（件数）。0=無効、1〜65536の2のべき乗。PROFILE=1が必要。
export AZAHAR_PROFILE_MEM_SAMPLE=0
# ゲストCPUコア別の実行・アイドル・終了理由をフレーム単位で集計。0=無効、1=有効。
export AZAHAR_PROFILE_RUNLOOP=0
# Linuxのエミュレーションスレッド実行時間・ランキュー待ちを集計。0=無効、1=有効。
export AZAHAR_PROFILE_SCHEDSTAT=0
# ゲストの再スケジュールなどを集計。0=無効、1=有効。
export AZAHAR_PROFILE_SCHEDULER=0
# 起動時のフォルト診断。0=無効、1=有効。
export AZAHAR_PROFILE_STARTUP_FAULT=0

# --- PICA / Vulkanプロファイル ---
# PICA描画処理の区間別時間とVulkan再利用状況を集計。0=無効、1=有効。
export AZAHAR_PROFILE_DRAW_DETAIL=0
# PICA投入・依存点・推定オーバーラップとGSP待ちを計測。0=無効、1=有効。
export AZAHAR_PROFILE_PICA=0
# Vulkan描画準備などの区間別時間を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_DRAW=0
# Vulkanの描画・転送寸法を確認する診断。0=無効、1=対応ビルドで有効（現行ソースに読取箇所なし）。
export AZAHAR_PROFILE_VK_RENDER_SCALE=0
# Vulkanの同期・ワーカー待ち・送信APIを集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_SYNC=0
# 上画面の表示提出・上限による省略を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_TOP_PRESENT=0
# Vulkanアップロードの回数・バイト数・時間を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_UPLOAD=0
# フレームあたりのVulkan描画負荷を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_WORKLOAD=0
# 右目向け描画・転送の省略判定を記録。0=無効、1=有効。
export AZAHAR_RIGHT_EYE_DIAGNOSTICS=0
# ホストGPUキューの滞留時間とワーカー待ちを集計。0=無効、1=有効。
export AZAHAR_PROFILE_GPU_LAG=0

# --- 音声・IPC・入力・バッテリープロファイル ---
# 音声・フレームペーシングの内訳を計測。0=無効、1=有効。
export AZAHAR_PROFILE_AUDIO_PACING=0
# DSP HLEの処理内訳を計測。0=無効、1=有効。
export AZAHAR_PROFILE_DSP_HLE=0
# IPC呼び出しの回数・時間を集計。0=無効、1=有効。
export AZAHAR_PROFILE_IPC=0
# HIDモーションセンサー読み取りを計測。0=無効、1=有効。
export AZAHAR_PROFILE_HID_MOTION=0
# バッテリー情報の取得とキャッシュを計測。0=無効、1=有効。
export AZAHAR_PROFILE_BATTERY=0
# RGDS入力イベントのトレースを記録。0=無効、1=有効。
export AZAHAR_RGDS_INPUT_TRACE=0

# 詳細計測時は PROFILE、PROFILE_CPU、PROFILE_DRAW_DETAIL、PROFILE_GUEST_PC、
# PROFILE_JIT_DIRECT、PROFILE_PICA、PROFILE_VK_SYNC、PROFILE_VK_WORKLOADを1にする。
# PROFILE_FASTMEMは0のまま（直接変換JITを維持）。

# --- 描画経路の追加計測と比較設定 ---
# VulkanのGPU処理時間を計測。0=無効。
export AZAHAR_PROFILE_VK_GPU=0
# シェーダー実行と頂点出力の内訳を計測。0=無効。
export AZAHAR_PROFILE_SHADER_PATH=0
# ARM64 GS 三角形2枚の一括出力比較 0=従来 1=一括
export AZAHAR_GS_EMIT_PAIR=1
# 頂点再利用 0=OFF 1=従来版 2=三角形ペア軽量版 3=組み立て時に再利用
export AZAHAR_VK_REUSE_TRIANGLE_VERTICES=0
# Vulkan描画処理の内訳を計測。0=無効。
export AZAHAR_PROFILE_VK_RENDER_SPLIT=0
# Vulkanのコピー経路を集計。0=無効。
export AZAHAR_PROFILE_VK_COPY_PATH=0
# 上画面のスワップチェーンに4枚の画像を要求。0=無効。
export AZAHAR_VK_TOP_FOUR_IMAGES=1
# 下画面のスワップチェーンに4枚の画像を要求。0=無効。
export AZAHAR_VK_BOTTOM_FOUR_IMAGES=1
# 下画面の画素を調査。0=無効。
export AZAHAR_PROFILE_VK_BOTTOM_PIXELS=0
# 計測用に下画面の表示提出を省略。0=無効。
export AZAHAR_PROFILE_VK_SKIP_BOTTOM_PRESENT=0
# Vulkanの直接表示経路を使用。0=無効。
export AZAHAR_VK_DIRECT_PRESENT=1
# 上画面の転送。0=通常、1=条件が合う場合に単純コピー。
export AZAHAR_VK_TOP_SIMPLE_COPY=0
# 上画面の画像取得。0=早期、1=早期＋非ブロッキング再試行、2=直前のみ。
export AZAHAR_VK_TOP_ACQUIRE_MODE=0
# 表示用転送の同期を有効化。0=無効。
export AZAHAR_VK_PRESENT_TRANSFER_SYNC=0
# CPU負荷の比較テストを実行。0=無効。
export AZAHAR_CPU_TEST=0
# 上画面の提出間隔の制限（ミリ秒）。0=無効。
export AZAHAR_VK_TOP_SUBMIT_GATE_MS=0
# Vulkanの完了待ちを条件付きで行う。0=無効。
export AZAHAR_VK_CONDITIONAL_TICK_WAIT=0

