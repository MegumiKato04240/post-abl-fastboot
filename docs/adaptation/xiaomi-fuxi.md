# Xiaomi 13（`xiaomi-fuxi` / SM8550）PABL-FB 适配说明

[返回 README](../../README.md) | [小米（Xiaomi）设备适配速查](xiaomi.md) | [新设备适配完整指南](new-device-guide.md)

本文档记录 Xiaomi 13（`fuxi` / 型号 `2211133C`）按上游最新 `main` 与 Redmi K70（`xiaomi-vermeer`）结构重建的适配档案与验证状态。设备档案位于 `config/devices/sm8550/xiaomi-fuxi.json`。

## 设备与固件基线

| 项目 | 参数 |
| --- | --- |
| 设备档案 | `config/devices/sm8550/xiaomi-fuxi.json` |
| 机型 / 代号 / 型号 | Xiaomi 13 / `fuxi` / `2211133C` |
| SoC / 平台包 | SM8550 / `KailuaPkg` |
| 原厂固件基线 | HyperOS `OS4.0.3.0.XMCCNXM`（Android 17） |
| 显示 | `1080x2400` CMD OLED（`Panel_M3_38_0c_0a_dsc_cmd.xml`），顶部挖孔安全区 `120` px |
| 启动镜像 | BootImg v4，pagesize 4096；输出 `uefi_fuxi_nosb_v4.img` |
| OEM 配置 | `OemPlatformLibXiaomi`，`fastboot_hotkey: vol_up_down`，`boot_hw_wdog_guard: false`，`supports_no_avb: true` |
| 覆盖层 | 上游 `main` 的公共 `KailuaPkg` + `Device/xiaomi-fuxi/` 纯源码覆盖层 |

原厂固件基线哈希写入 `firmware_extract` 并由 `scripts/extract_dxe.py` 强校验：

| 文件 | SHA-256 |
| --- | --- |
| `uefi.img`（裁剪 ELF 零填充后） | `80d1e59ac08c537d9bfb6b12bd6d595fa1831841ffd8d1cdf7694837586ca5bd` |
| `vendor_boot.img` | `f38a49e799c030ec31dd3157f2abb1d19058a3a2dd9b71b1e1bff4bf7cb01644` |
| Android DTB（根型号 `Qualcomm Technologies, Inc. Kalama v2 SoC`） | `a4da2abd854091c425019b66a1892e75efe47110872893bf4d11e8724033fc74` |

## 最小 Post-ABL 驱动补丁原则

与 K70 新适配思路一致，仅保留语义明确的最小补丁集，不提交任何 OEM `.efi`、`.depex`、Android DTB 或分区表进 Git；本地提取产物存放在 `extracted/sm8550/xiaomi-fuxi/`（已被 `.gitignore` 忽略）。

本方案相对旧分支的核心差异：

- 当前省略 `ProjectInfoDxe`。早期日志中 ADC 报错后的 `Device Error` 加载地址对应 `QcomChargerDxeLA`。为兼容该路径，对 `QcomChargerDxeLA` 的 `0x07F04` 返回 `PlatformM3`（2），并保留 Battery ID 50000Ω（`0x0D980`）与温度固定 25°C（`0x0DDBC`、`0x0DDC4`），共 4 处。
- 共 7 个驱动、14 处补丁点（旧测试分支曾达 8 个驱动、40 处补丁点，`UFSDxe` 单驱动 20 处）：
  - `ClockDxe`：仅将 `0x0C52C` 的关闭 DCD 依赖时钟调用（`bl 0x5d80`）替换为 `nop`（`1f2003d5`），保留 `ClockDCDEnableDependencies` 使能循环。替换旧版 `0x0C484` 跳过整个使能与关闭循环的做法。
  - `SPMIDxe` 恢复 fuxi 旧版的 `0x01554` 补丁，并保留 `0x02EAC`。两个位置均返回 0。诊断版 `412a324` 在充电初始化经 `PmicDxe` 调用 `SPMI.dll` 时，`+0x38A0` 读取 `0x0C79C008` 触发同步外部中止（`ESR=0x96000010`）。两处补丁均应用后，驱动字节与四次成功启动的旧版一致。
  - `UFSDxe`：仅 `0x09574`（`210080d225050094`，以标志 1 调用 `0xaa0c`）与 `0x09E30`（`00008052c0035fd6`，跳过关闭例程 `0x176ac` 的唯一调用包装入口），去掉旧版 `0xFCF0` 跳板、`0x176AC` 入口覆写及全部 UIC 注入探针。反汇编确认 `0x176ac` 仅由 `0x9e38` 调用。
  - `UsbConfigDxe`：保留指令对齐的 `0x03F70`、`0x0538C` 条件分支跳转，跳过二次 IOMMU 绑定和退出时的 USB0 关闭分支。
  - `PmicDxe`：`0x14744`、`0x1CAF4`；`QcomWDogDxe`：`0x02378`。
  - `QcomChargerDxeLA`：共 4 处（见上方 `0x07F04` 项目编号回退说明）。
  - 不再对 `ResetRuntimeDxe` 打补丁。
- 给 `ClockDxe`、`UFSDxe`、`QcomWDogDxe` 应用上述补丁后，得到的 `.efi` SHA-256 与 K70（`xiaomi-vermeer`）档案中的补丁后哈希完全相同；`PmicDxe` 与 `QcomChargerDxeLA` 因基线其他段不同或保留 Battery ID 补丁而与 K70 不同。
- `APRIORI.inc` 按 K70 顺序将 `PmicDxe` 放在 `DiskIoDxe` / `UFSDxe` 之前（`I2CDxe` → `SPMIDxe` → `ResetRuntimeDxe` → `PmicDxe` → 存储驱动），并省略 `GlinkDxe`、`QRKSDxe` 与充电应用 `QcomChargerApp`。
- `ACPI/DSDT.aml` 使用 36 字节开源头部桩，`DeviceTreeBlob/Linux/linux-fuxi.dtb` 使用 72 字节空 FDT 占位桩；`extra_submodules` 声明 `Platforms/SurfaceDuoACPI` 供脚本初始化上游 ACPI 子模块。
- 锁状态直接沿用上游原生的 `DeviceInfoInit` 只读逻辑（原厂 `devinfo` 返回锁定时参考 StockABL handoff 修正内存 `is_unlocked`，不写回 `devinfo`）。
- 默认关闭早期屏幕日志（`PcdPablEarlyVerboseScreenLog = FALSE`），避免在开机 Logo 上叠加 PrePi 调试文字和顶部色条。调试时可临时改为 `TRUE` 并重新编译。

> **注意：由于 Battery Temperature 被替换为固定 25°C，Post-ABL / Fastboot 阶段软件层无法感知真实电池温度，严禁在高温或无人看管状态下长时间插线充电停留在 Fastboot 界面。** **fuxi 的 `boot_hw_wdog_guard` 为关闭状态，早期死循环不会由软件看门狗自动复位，遇到卡死只能单独长按电源键硬复位，严禁使用电源键 + 音量下组合键触发不断电热复位。**

## 提取、构建与验证

在 Linux / WSL 仓库根目录运行：

~~~bash
python3 scripts/extract_dxe.py --device sm8550/xiaomi-fuxi --firmware <OS4.0.3.0固件目录或种子包> --skip-if-cached
bash scripts/build.sh --lock-status
bash scripts/build.sh --target sm8550/xiaomi-fuxi --clean
python3 scripts/verify_rebuilt_images.py --device-spec sm8550/xiaomi-fuxi
~~~

脚本 `scripts/verify_rebuilt_images.py` 的机型专属断言由 `scripts/devices/xiaomi-fuxi/verify.py` 执行，额外锁定最小补丁表、排除 `ProjectInfoDxe`、`UFSDxe` 补丁后哈希以及上游原生锁状态日志，并禁止重新引入旧 `devinfo+abl` 补丁标记。

## HOB 缓存失效修复

实机阶段探针确认：`MemoryPeim` 创建 DXE Heap 的 Memory Allocation HOB 时表头正确（`0x0000000000300002`），全部内存映射 HOB 完成后仍正确，`ArmConfigureMmu` 调用前仍正确；但在 `ArmConfigureMmu` 返回后立即变为 `0x0000000000001000`，同时 HOB 列表末尾因页表分配从 `0xBAB00C98` 增至 `0xBAB01298`。页表分配路径已对新建页表执行缓存失效，但未失效预先写入的 HOB 列表，导致开启数据缓存后读到旧缓存行。

修复位于 `src_overlay/MU_BASECORE/UefiCpuPkg/Library/ArmMmuLib/AArch64/ArmMmuLibCore.c`：在 `ArmConfigureMmu` 开启数据缓存和 MMU 前，对 `EfiMemoryBottom..EfiFreeMemoryBottom` 的 HOB 区域调用 `InvalidateDataCacheRange`。带阶段探针的验证镜像连续 11 次临时启动均进入 PABL v3.1.0，未再出现 HOB 表头损坏。

## 当前验证状态

截至 2027 年 1 月 2 日：

- 统一提取脚本已通过 64 个原厂 DXE（当时为 7 个驱动、13 处补丁）、54 个 RawFiles 与目标 Android DTB 的基线及哈希校验，并导出确定性最小种子包。
- 初版纯 K70 补丁组合（12 点、加载 `ProjectInfoDxe`）在最新主线上干净构建通过：第 1 次临时启动成功（约 18 秒枚举 PABL USB，原生锁状态逻辑给出 `devinfo-part` / `unlocked=yes`，无需 `devinfo+abl` 补丁），但出现 ADC 错误，电压读数为零。第二次没能枚举 Fastboot，照片最后一行无法确定具体卡点。
- 旧版 v2.1.0 HOB 诊断镜像首次及追加三次均成功。主线 `58dce8a` 两次未枚举 PABL Fastboot，设备回到 Android，用户观察到黄色日志。旧试机未留存异常寄存器。随后用 `412a324` 拍到充电初始化期间的 SPMI 访问异常。
- HOB 回归测试可运行 `python3 scripts/devices/xiaomi-fuxi/tests/test_hob_walk.py --edk2-root "$WORK_DIR/mu_aloha_platforms"`。若 PlatformPeim 返回错误，PrePi 停止并显示 FAILED，此时需单独长按电源键恢复。
- 在基于上游 `main`（`ef19302`，非浅克隆）的干净分支与独立 WSL ext4 构建工作区上完成 `--clean` 干净构建，`verify_rebuilt_images.py` 输出 `ALL VERIFICATION CHECKS PASSED.`。
- 2027-01-02：定位并修复 `ArmConfigureMmu` 启用缓存后暴露 HOB 列表陈旧缓存行的问题；带探针镜像连续 11 次临时启动进入 PABL v3.1.0。
- 2027-01-02：将 `pabl_fb_b` 写入设备并通过 PABL `oem boot-android` 启动 B 槽 Android 成功：`ro.boot.verifiedbootstate=green`、`ro.boot.vbmeta.device_state=locked`、`sys.boot_completed=1`，内核命令行包含 PABL 注入的参数，显示与触摸正常。
- 2027-01-02：`ShareKeyMintInfoWithSPU()` 的 fuxi 特例通过新增 `PcdOemXiaomiSkipSpssShare`（默认 `FALSE`，仅 fuxi 置 `TRUE`）与 `OemPlatformShouldSkipSpssKeyMintShare()` 门控，避免 SPSS 协议回调跳转到无效地址；其他小米和 Lenovo 机型保持上游 SPSS 路径。
- 2027-01-02：恢复 `0xA7000000` FD Reserved I 保留区，并在 `record-early-klog=1` 时同时禁用原厂 `/reserved-memory` 下的 `ramoops` 节点后，新镜像通过 `oem boot-android` 13 秒内恢复 ADB，`sys.boot_completed=1`、`verifiedbootstate=green`、`device_state=locked`、当前槽位 B。
- 2027-01-02：原厂 DTB 的 `ramoops@0xa7000000` 与 PABL `FD Reserved I` 完全重叠，此前仅在 `record-early-klog=1` 时禁用，导致关闭该开关（如安装 OTA 桥接模块后）时内核交接后立即复位。现将节点禁用逻辑与 early-klog 解耦：新增 `StockRamoopsNodeOverlapsPablMemory()` 按 `reg` 区间判断重叠，`DisableStockQcomRamoopsNode()` 增加 `All` 参数；只要原厂 ramoops 节点与 `FD Reserved I` 重叠就无条件禁用。实机在 `record-early-klog=no` 下通过 `oem boot-android` 13 秒恢复 ADB，`sys.boot_completed=1`、`verifiedbootstate=green`、`device_state=locked`，`pabld` 正常运行。
- 2027-01-02：`pabl_ota_bridge` 已在设备上部署，`pabld` 进程正常运行；模块安装会把 `misc` 中的 `record-early-klog` 重置为关闭并更新 PABL 前端镜像，上述 ramoops 节点解耦修复即由此暴露并解决。
- 已知限制：测试机音量减键硬件失灵，`Vol Up + Vol Down`（`SCAN_ESC`）热键拦截未能实测；设备处于 NO_AVB 回锁态（`vb-mode=noavb-green`），原厂 Fastboot 拒绝 `fastboot boot`，后续试机走 `pabl_fb` 刷写路径；`oem set-primary-boot android` 直启与原厂无 PABL 引导的往返未纳入本轮验证。
- 2027-01-02：连续 3 轮 `adb reboot pabl` → PABL-FB → `oem boot-android` → Android 往返稳定通过：`pabld` 拦截重启目标后 12 秒枚举 PABL Fastboot，`oem boot-android` 后 14~15 秒枚举 ADB，每轮均回到 `sys.boot_completed=1`、`verifiedbootstate=green`、`device_state=locked`、槽位 B。
- 2027-01-02：OTA Bridge 基线核对与导入。只读核对发现 `pabld` 安装时从活动槽抓取的 `pinned/abl.img`、`pinned/xbl.img` 为 NO_AVB 替换版而非原厂（与 12/25 三份原厂读回备份及 `OS4.0.3.0` 固件包哈希均不同），`ksud boot-restore` 自动导出的 `stock/slot_b/init_boot.img` 与原厂差异约 108 万字节，均不可作为基线。改用 12/25 经 manifest 校验的原厂读回镜像执行 `pabld init-baseline --slot b --stock-abl ... --stock-xbl ... --stock-init-boot ... --no-capture`，三区均 `Imported CLEAN`，`baseline.meta` 为 `CLEAN (user_clean_import)`；`pabld status` 由 `Baseline ❌` / `Incr OTA NOT READY` 变为 `Baseline ✅ | Pinned ✅ | VBHash ✅`，全量与增量 OTA 均 READY。该步骤仅写 `/data/adb/pabl_ota/stock/`，未触碰物理分区。
- 2027-01-02：NO_AVB 回锁态验收。`fastboot oem verify-oem-rot` 返回 `PASS (OEM RoT active)`（`vb_mode=noavb-green`、`device_state=locked`、`vbh_source=avb2-live-chain`、`chain_keys=match`、`vbh_sha256=5d4f9056...9696a`、`oem_pk_source=vbmeta_b`、`devinfo-source=rpmb`）；系统内 `/proc/bootconfig` 与 `ro.boot.*` 对齐 `verifiedbootstate="green"`、`vbmeta.device_state="locked"`、`dp="0x0"`、`vbmeta.size="11712"`、`veritymode="enforcing"`，digest 与 PABL 侧 VBH 一致；`oem super-partition-state all` 为 `HEALTHY`、`required_active: 7/7`、10 个动态分区全部 `ok`。现役 `vbmeta_b` / `vbmeta_system_b` 与 12/25 原厂备份仅 `flags` 不同（原厂 `0x2` 验证已禁用，现役 `0x0`），描述符、公钥与 rollback 一致。
- 2027-01-02：重启矩阵与锁定态验收（设备所有者实测）：从 PABL 启动到 Android、Recovery、FastbootD、原厂 Bootloader、EDL 均正常；NO_AVB 回锁态下清数据后可正常重启到 Recovery，锁定态系统测试环境与谷歌完整性通过，锁定态进入 EDL 正常。尚未实测的仅剩真实增量 / 全量 OTA 及 OTA 事件向 `ksud` 修补插件的派发（需等待实际系统更新推送；当前 `pabld status` 已显示全量与增量 OTA 均 READY）。
