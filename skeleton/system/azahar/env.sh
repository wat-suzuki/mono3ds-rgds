# ==========================================
# mono3DS RGDS - 最終リリース用環境変数設定
# ==========================================

# --- 基本・ハードウェア設定 ---
# 描画バックエンド。vulkan=Vulkan（対応ビルドが必要）、gles=OpenGL ES。
export AZAHAR_GRAPHICS_API=vulkan
# Vulkanドライバー。system=システム標準、malisx2=同梱Maliドライバー。
export AZAHAR_VULKAN_DRIVER=malisx2
# malisx2ドライバーの配置先。ドライバー一式がある絶対パスを指定。
export AZAHAR_MALISX2_DIR=/mnt/sdcard/malisx2/0.6.1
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
# 過負荷時だけ音声タイムストレッチを停止。0=無効、1=有効。
export AZAHAR_AUTO_STRETCH_OFF=0

# --- 描画・表示・動的負荷制御（RK3568 / Mali-G52向け） ---
# ハードウェアシェーダーを使用。0=無効、1=有効。
export AZAHAR_HW_SHADER=1
# 映像出力の垂直同期。0=無効、1=有効。
export AZAHAR_VSYNC=0
# 対象場面で立体視の右目向け描画・転送を省略。0=無効、1=有効。
export AZAHAR_DISABLE_RIGHT_EYE=1
# ゲーム画面の更新がない回の再表示を省略。0=無効、1=有効。
export AZAHAR_SKIP_DUPLICATE_FRAMES=1
# 過負荷時の上画面の最大表示FPS。0=無効、30=自動FPS上限。対応する分離画面構成が必要。
export AZAHAR_VK_AUTO_TOP_FPS=0 
# 下画面の通常の表示分周。1=毎回表示可能、2=2フレームごと。対応する分離画面構成が必要。
export AZAHAR_VK_BOTTOM_DIVISOR=2
# 下画面の変更を追跡し、必要な更新を表示。0=無効、1=有効。対応する分離画面構成が必要。
export AZAHAR_VK_BOTTOM_ADAPTIVE=1
# 過負荷時の下画面分周。0・1=無効、2〜16=分周。通常の分周より大きい場合に適用。
export AZAHAR_VK_AUTO_BOTTOM_DIVISOR=4
# 過負荷と判定する平均フレーム処理時間の閾値（µs）。正の整数。Vulkanの自動表示制御・音声制御とPDC0自動間引きで共有。
export AZAHAR_VK_AUTO_ON_US=19000
# Vulkan側が過負荷判定を解除するまでの保持数（描画のあるフレーム）。0=追加保持なし、正の整数=保持数。PDC0自動間引きには適用されない。
export AZAHAR_VK_AUTO_HOLD=60
# 対象のARM GPU向けSPIR-VシェーダーでTEV演算の精度制約を緩和。0=無効、1=有効。
export AZAHAR_VK_RELAXED_TEV=1
# 条件を満たすZバッファ描画で深度変換をビューポートへ移す。0=無効、1=有効。
export AZAHAR_VK_VIEWPORT_DEPTH=1
# 上画面VBlank通知の固定分周。1=毎回、2=隔回。AUTOが1のときは自動制御が優先される。
export AZAHAR_GSP_PDC0_DIVISOR=1
# 上画面VBlank通知を負荷に応じて段階的に省く。0=固定分周、1=自動（省略なし→6/4/3/2回に1回省略）。ゲーム進行が遅くなる場合がある。
export AZAHAR_GSP_PDC0_AUTO=1

# --- シェーダー・Vulkanキャッシュ最適化 ---
# シェーダーのディスクキャッシュ。0=無効、1=有効。
export AZAHAR_DISK_SHADER_CACHE=1
# Vulkanシェーダーの非同期コンパイル。0=無効、1=有効。
export AZAHAR_VK_ASYNC_SHADERS=1
# 一致するフレームバッファの検索結果を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_FRAMEBUFFER_LOOKUP=1
# 再利用可能な頂点・インデックスのアップロード結果を使い回す。0=無効、1=有効。
export AZAHAR_VK_REUSE_GEOMETRY_UPLOAD=1
# Vulkanアップロード領域を再利用する際の同期待ちを可能なら後ろにずらす。0=無効、1=有効。
export AZAHAR_VK_DEFER_UPLOAD_WAIT=1
# 一致するVulkanパイプラインの検索結果を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_PIPELINE_LOOKUP=1
# 描画用Vulkanディスクリプタを条件付きで再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_DRAW_DESCRIPTORS=1
# シェーダーの乗算を厳密に再現。0=無効、1=有効。
export AZAHAR_ACCURATE_MUL=0

# --- 副作用確認済み・不要機能のため無効化（0固定） ---
# 一致するテクスチャバインドを再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_TEXTURE_BINDINGS=0
# 一致するフラグメントシェーダーの検索結果を再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_FRAGMENT_SHADER=0
# 一致する頂点・インデックスバインドを再利用。0=無効、1=有効。
export AZAHAR_VK_REUSE_VERTEX_BINDINGS=0
# 反復描画のフレームあたり上限。0=無制限、正の整数=上限。MODE=1で適用。
export AZAHAR_VK_REPEAT_DRAW_FRAME_BUDGET=0
# 反復描画の省略方式。0=無効、1=グループごとの上限方式、2=条件を満たすグループを省略。
export AZAHAR_VK_REPEAT_DRAW_MODE=0
# ゲストCPUのアイドル処理の高速経路。0=無効、1=有効。
export AZAHAR_RUNLOOP_IDLE_FASTPATH=0
# テクスチャのデタイル処理でARM NEONを使用。0=無効、1=有効（対応ビルド）。
export AZAHAR_NEON_DETILE=0
# ETCテクスチャのデコードでARM NEONを使用。0=無効、1=有効（対応ビルド）。
export AZAHAR_NEON_ETC=0
# JITの定数伝播を停止。0=最適化を使用、1=停止。
export AZAHAR_JIT_DISABLE_CONST_PROP=0
# JITのレジスタGet/Set最適化を停止。0=最適化を使用、1=停止。
export AZAHAR_JIT_DISABLE_GET_SET=0

# --- CPU / JIT / 周辺機器ポーリング最適化 ---
# 同一ページテーブルでのJIT切り替えを簡略化。0=無効、1=有効。
export AZAHAR_JIT_SAME_PAGE_TABLE_FASTPATH=1
# ARM64 JITの高速メモリアクセス。0=無効、1=対応環境で有効化を試みる。
export AZAHAR_ARM64_FASTMEM=1
# SDL入力のポーリング間隔。0=追加ポーリングなし、2・4=間隔（ms）。
export AZAHAR_INPUT_POLL_MS=4
# HIDモーションセンサー処理。0=通常、1=無効化。
export AZAHAR_HID_MOTION_OFF=1
# バッテリー情報のキャッシュ時間（ms）。0=無効、正の整数=保持時間。
export AZAHAR_BATTERY_CACHE_MS=2000

# ==========================================
# 計測・診断（リリース時はすべて0固定）
# ==========================================

# --- 基本パフォーマンス・フレーム計測 ---
# 速度とゲームFPSの定期出力。0=無効、1=有効。
export AZAHAR_PERF=0
# フレームごとの詳細性能ログ。0=無効、1=有効。
export AZAHAR_PERF_DETAIL=0
# フレーム時間の記録を有効化。0=無効、1=有効。
export AZAHAR_RECORD_FRAME_TIMES=0
# 対応ランチャーでRunLoopのperf記録を取得。0=無効、1=有効。
export AZAHAR_RECORD_RUNLOOP_PERF=0

# --- CPU / JIT / メモリ診断 ---
# RGDSフックによるハードウェア診断。0=無効、1=有効。
export AZAHAR_HW_PROBE=0
# ARM64メモリアクセスの起動時比較ベンチマーク。0=無効、1=有効。
export AZAHAR_BENCH_FASTMEM=0
# JITのコンパイル・コードキャッシュ診断。0=無効、1=有効。
export AZAHAR_JIT_DIAGNOSTICS=0
# RGDS区間プロファイラでCPU時間も計測。0=無効、1=有効。PROFILE=1が必要。
export AZAHAR_PROFILE_CPU=0
# 高速メモリアクセス経路の診断集計。0=無効、1=有効。
export AZAHAR_PROFILE_FASTMEM=0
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

# --- PICA / Vulkan 描画プロファイル ---
# RGDSフックの区間プロファイラ。0=無効、1=有効。
export AZAHAR_PROFILE=0
# 詳細区間のサンプル間隔（件数）。0=無効、1〜65536の2のべき乗。PROFILE=1が必要。
export AZAHAR_PROFILE_DETAIL_SAMPLE=0
# PICA描画処理の区間別時間とVulkan再利用状況を集計。0=無効、1=有効。
export AZAHAR_PROFILE_DRAW_DETAIL=0
# PICA投入・依存点・推定オーバーラップとGSP待ちを計測。0=無効、1=有効。
export AZAHAR_PROFILE_PICA=0
# Vulkan描画準備などの区間別時間を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_DRAW=0
# Vulkanの描画・転送寸法を確認する診断。0=無効、1=対応ビルドで有効（現行ソースに読取箇所なし）。
export AZAHAR_PROFILE_VK_RENDER_SCALE=0
# Vulkanの反復描画候補と省略状況を集計。0=無効、1=有効。
export AZAHAR_PROFILE_VK_REPEAT_DRAW=0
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

# --- 音声・IPC・入力・バッテリー診断 ---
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
