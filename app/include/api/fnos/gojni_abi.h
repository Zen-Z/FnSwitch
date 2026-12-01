#pragma once
/*
 * gojni_abi.h -- libgojni.so (FNTV Android P2P SDK) 的 C ABI 声明
 *
 * 目标库: libgojni.so  (Android arm64-v8a, Go 1.24.5, gomobile 生成)
 * SHA-256: 8d29daadd38ef1e448ceaa4f23c0b5f8704e238838737f42a0e69a8ad4cd28e2
 *
 * 这些 `_cgoexp_*` 是 Go 的 cgo 导出符号, 与 JNI 包装器
 * (Java_trimcon_Trimcon_setToken 等) 是同一套 C ABI 的两个入口。
 * JNI 那层只是先调 go_seq_from_java_string() 再跳进来, 所以绕过 JVM
 * 直接调 `_cgoexp_*` 是可行的 -- 这一点已由反汇编与 Ghidra 伪码确证。
 *
 * ---- ABI 约定 (arm64 AAPCS64) -------------------------------------------
 *   GoString { char* p; size_t n; } 按值传递 -> x0=p, x1=n
 *   多参数时按字段顺序铺进连续整数寄存器:
 *       SetServer(GoString host, int64 port) -> x0=host.p, x1=host.n, x2=port
 *   返回值用隐藏指针: 调用方把结果槽地址放进 x0,
 *   字符串返回值回写 [x0]=p, [x0+8]=n, 函数本身返回 void。
 *
 * ---- 与现有实现的衔接 ------------------------------------------------
 *   FNTV 的 Java 侧 P2PConnectPluginImpl (defpackage/C1125ew.java) 调用序列:
 *       Trimcon.setToken / setServer / setRunId / setLogLevel / setStunServer /
 *       setVisitServer / setVisitorName / setVisitSecretKey
 *           -> Trimcon.startWithPort(9018)
 *   对应下面的 gojni_trimcon_* 一组。
 *   V2 协议走 Tpps.applyConfigJSON(整段 JSON) + Tpps.startWithPort(9018),
 *   对应 gojni_tpps_* 一组。
 *   ApplyServer 字段映射 (P2P-FLOW.md 2.3.1):
 *       t=token  s=visitSecretKey  ip+port=server  nasId=visitServer
 *       connectConfig.stunServer=stunServer  protocol=传输层(默认 quic)
 *
 * ---- 重要限制 --------------------------------------------------------
 *   注意: 本头文件只描述 ABI, 不提供可运行的实现。
 *     实测在 glibc + qemu 上 dlopen 会在 Go 运行时初始化阶段段错误 (SIGSEGV),
 *     原因是 Go runtime 依赖 Bionic 的线程/TLS/信号语义, 而不是 POSIX 子集。
 *     `_cgoexp_*` 两侧还依赖 x28 (g 寄存器) 做栈检查, 由 Go 运行时维护。
 *     因此这些符号只能在能正常初始化 Go runtime 的进程里调用:
 *       Android (真机/模拟器) 或已移植 runtime 的 Switch。
 *     在 Switch 上使用时, 还必须自行补出 pthread / TLS / dlopen 一层,
 *     并让 libgojni.so 的 verneed 从 "LIBC" 解析到该层。
 *
 * ---- 边界声明 --------------------------------------------------------
 *   以上结论来源: readelf -d / --dyn-syms / -V, aarch64 objdump 反汇编,
 *   Ghidra 12.1.4 伪码 (decomp/native/arm64-v8a/libgojni/)。
 *   未验证项: 运行时的状态机语义, StartWithPort 的真实返回码分布,
 *   Go 侧对入参的合法性校验。这些需要真实 Android 环境 + 服务端配合确认。
 */

#include <cstddef>
#include <cstdint>

// 仅在真正执行调用时（Android / 已移植 runtime 的目标）定义此宏。
#define FNOS_GOJNI_LINKAGE extern "C"

namespace fnos::gojni {

// Go string 的 C 表示。必须是 {pointer, length} 顺序、8 字节对齐,
// 与 Go 运行时侧的 go_string 一致。
struct GoString {
    const char* data;
    std::size_t len;
};

// 从 C 字符串构造。注意生命周期: 调用期间源字符串必须保持有效。
inline GoString makeString(const char* s) {
    std::size_t n = 0;
    if (s) { while (s[n] != '\0') ++n; }
    return GoString{ s, n };
}

// Java 侧对 native 返回值的判断约定（C1125ew.java: 返回值 == 1 视为启动成功）。
constexpr std::int64_t kStartOk = 1;

} // namespace fnos::gojni

// ============================================================================
//  cgo 导出符号的实际调用约定（重要）
// ============================================================================
//  每个 `_cgoexp_*` 只接收一个 x0: 指向一个 frame 结构体的指针。
//  frame 的字段顺序是先参数、后返回值（Go cgo export ABI）。
//  例如 SetServer 的 frame 是 {GoString host; int64 port}, 对应:
//      x0=[frame+0] host.ptr, x1=[frame+8] host.len, x2=[frame+16] port
//  StartWithPort 的 frame 是 {int64 port; int64 ret}, 对应:
//      x0=[frame+0] port, 函数返回后 [frame+8]=ret
//  这与"多个 C 参数"不同; 下面所有声明都采用单一 frame 指针。
//
//  证据:
//    SetServer      aarch64 objdump 0x64bfa0: ldr x1,[x0,#8]; ldr x3,[x0]; ldr x0,[x0,#16]
//    StartWithPort  0x64c570: ldr x2,[x0]; ... str x0,[x1,#8]
//    GetVersion     0x64c6c0: str x2,[x0,#8]; ... str x3,[x0]
//    ApplyConfigJSON 0x64d6e0: ldp x0,x1,[x0]; ... write result at frame+0x10

namespace fnos::gojni {

// --- 4ec3b2c2d402: trimcon-mobile 公开面 ---
struct SetTokenFrame { GoString token; };
struct SetServerFrame { GoString host; std::int64_t port; };
struct StringArgFrame { GoString value; };
struct StartWithPortFrame { std::int64_t port; std::int64_t ret; };
struct StartWithSocketFrame { GoString socket; std::int64_t ret; };
struct GetConnectStatusFrame { std::int64_t ret; };
struct GetVersionFrame { GoString ret; };
struct StopFrame {};

// --- 6778615864ac: gomobile proxy 层 ---
struct ProxySetTokenFrame { GoString token; };
struct ProxySetServerFrame { GoString host; std::int64_t port; };
struct ProxyStartWithPortFrame { std::int64_t port; std::int64_t ret; };
struct ProxyStartWithSocketFrame { GoString socket; std::int64_t ret; };
struct ProxyGetConnectStatusFrame { std::int64_t ret; };
struct ProxyGetVersionFrame { GoString ret; };
struct ProxyApplyConfigJSONFrame { GoString json; GoString ret; };
struct ProxyErrorFrame { std::int32_t ref; GoString ret; };
struct ProxyStopFrame {};

} // namespace fnos::gojni

extern "C" {

// ---------------- trimcon-mobile (4ec3b2c2d402) ----------------
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetToken(fnos::gojni::SetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetServer(fnos::gojni::SetServerFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetRunId(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetLogLevel(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetLogFile(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetStartIp(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetStunServer(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetStunUserName(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetStunRealm(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetVisitServer(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetVisitorName(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_SetVisitSecretKey(fnos::gojni::StringArgFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_StartWithPort(fnos::gojni::StartWithPortFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_StartWithSocket(fnos::gojni::StartWithSocketFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_GetConnectStatus(fnos::gojni::GetConnectStatusFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_GetVersion(fnos::gojni::GetVersionFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_4ec3b2c2d402_Stop(fnos::gojni::StopFrame* f);

// ---------------- gomobile proxy (6778615864ac) ----------------
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetToken(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetServer(fnos::gojni::ProxySetServerFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetRunId(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetLogLevel(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetLogFile(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetStartIp(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetStunServer(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetStunUserName(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetStunRealm(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetVisitServer(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetVisitorName(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__SetVisitSecretKey(fnos::gojni::ProxySetTokenFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__StartWithPort(fnos::gojni::ProxyStartWithPortFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__StartWithSocket(fnos::gojni::ProxyStartWithSocketFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__GetConnectStatus(fnos::gojni::ProxyGetConnectStatusFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__GetVersion(fnos::gojni::ProxyGetVersionFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytrimcon__Stop(fnos::gojni::ProxyStopFrame* f);

FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxy_error_Error(fnos::gojni::ProxyErrorFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__ApplyConfigJSON(fnos::gojni::ProxyApplyConfigJSONFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__StartWithPort(fnos::gojni::ProxyStartWithPortFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__StartWithSocket(fnos::gojni::ProxyStartWithSocketFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__GetConnectStatus(fnos::gojni::ProxyGetConnectStatusFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__GetVersion(fnos::gojni::ProxyGetVersionFrame* f);
FNOS_GOJNI_LINKAGE void _cgoexp_6778615864ac_proxytpps__Stop(fnos::gojni::ProxyStopFrame* f);

} // extern "C"

// ============================================================================
//  使用示例（伪代码, 仅在具备真实 runtime 的环境里可执行）
// ============================================================================
#if 0  // EXAMPLE:
#include "api/fnos/gojni_abi.h"

using namespace fnos::gojni;

// 1) 从 POST /api/v1/visit/info 拿到的 FnConnectP2PModel, 按 P2P-FLOW.md 2.3.1 填参


SetTokenFrame fToken{ makeString(applyServer.t.c_str()) };
_cgoexp_4ec3b2c2d402_SetToken(&fToken);

SetServerFrame fServer{ makeString(applyServer.ip.c_str()), applyServer.port };
_cgoexp_4ec3b2c2d402_SetServer(&fServer);

StringArgFrame fRun{ makeString(localRunId.c_str()) };
_cgoexp_4ec3b2c2d402_SetRunId(&fRun);
StringArgFrame fLog{ makeString(logLevel.c_str()) };
_cgoexp_4ec3b2c2d402_SetLogLevel(&fLog);
StringArgFrame fStun{ makeString(connectConfig.stunServer.c_str()) };
_cgoexp_4ec3b2c2d402_SetStunServer(&fStun);
StringArgFrame fVisit{ makeString(model.nasId.c_str()) };
_cgoexp_4ec3b2c2d402_SetVisitServer(&fVisit);
StringArgFrame fName{ makeString(visitorName.c_str()) };   // "v-" + fnId
_cgoexp_4ec3b2c2d402_SetVisitorName(&fName);
StringArgFrame fSecret{ makeString(applyServer.s.c_str()) };
_cgoexp_4ec3b2c2d402_SetVisitSecretKey(&fSecret);

// 2) 启动本地 9018 代理, 播放器把流地址指向 http://127.0.0.1:9018
StartWithPortFrame fStart{ 9018, 0 };
_cgoexp_4ec3b2c2d402_StartWithPort(&fStart);
if (fStart.ret != kStartOk) { /* 启动失败 */ }

// 3) 轮询连接状态
GetConnectStatusFrame fStatus{ 0 };
_cgoexp_4ec3b2c2d402_GetConnectStatus(&fStatus);

// 4) 获取版本
GetVersionFrame fVer{};
_cgoexp_4ec3b2c2d402_GetVersion(&fVer);

// 5) 收尾
StopFrame fStop{};
_cgoexp_4ec3b2c2d402_Stop(&fStop);

#endif
