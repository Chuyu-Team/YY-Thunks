#if (YY_Thunks_Target < __WindowsNT6_1)
#include <bcrypt.h>
#include <wincrypt.h>
#endif

#if (YY_Thunks_Target < __WindowsNT6) && !defined(__Comment_Lib_advapi32)
#define __Comment_Lib_advapi32
#pragma comment(lib, "Advapi32.lib")
#endif

#if (YY_Thunks_Target < __WindowsNT6_1) && (YY_Thunks_Target >= __WindowsNT6 || __YY_Thunks_libs) && !defined(__Comment_Lib_bcrypt)
#define __Comment_Lib_bcrypt
#pragma comment(lib, "bcrypt.lib")
#endif

#if (YY_Thunks_Target < __WindowsNT6) && !defined(__Comment_Lib_crypt32)
#define __Comment_Lib_crypt32
#pragma comment(lib, "Crypt32.lib")
#endif

namespace YY::Thunks
{
#if defined(YY_Thunks_Implemented) && YY_Thunks_Target < __WindowsNT6
    namespace
    {
        /// <summary>
        /// 将内存从 _pSrc 移动到 _pDst，同时颠倒字节序。
        /// </summary>
        /// <param name="_pDst"></param>
        /// <param name="_pSrc"></param>
        /// <param name="_cbData"></param>
        /// <returns></returns>
        static void __fastcall MoveAndReverse(BYTE* _pDst, const BYTE* _pSrc, size_t _cbData)
        {
            auto _pDstEnd = _pDst + _cbData;
            auto _pSrcEnd = _pSrc + _cbData;

            if (_pDstEnd <= _pSrc || _pSrcEnd <= _pDst)
            {
                // 无交叉
                // Src: [--------]
                // Dst:            [--------]
                while (_pSrcEnd != _pSrc)
                {
                    --_pSrcEnd;
                    *_pDst = *_pSrcEnd;
                    ++_pDst;
                }
            }
            else
            {
                // 存在交叉
                if (_pDst <= _pSrc)
                {
                    // 交叉情况1
                    // Src:    [--------]
                    // Dst: [--------]
                    while (_pDst != _pSrc)
                    {
                        --_pSrcEnd;
                        *_pDst = *_pSrcEnd;
                        ++_pDst;
                    }
                }
                else
                {
                    // 交叉情况2
                    // Dst:    [--------]
                    // Src: [--------]
                    while (_pSrc != _pDst)
                    {
                        --_pDstEnd;
                        *_pDstEnd = *_pSrc;
                        ++_pSrc;
                    }
                }

                // 交换层叠区域
                while (_pDst < _pDstEnd)
                {
                    --_pDstEnd;
                    // std::swap
                    auto _Tmp = *_pDst;
                    *_pDst = *_pDstEnd;
                    *_pDstEnd = _Tmp;
                    ++_pDst;
                }
            }
        }

        static ULONG __fastcall GetBCryptPublicExpLength(DWORD _uPubExp) noexcept
        {
            if (_uPubExp <= 0xFFu)
            {
                return 1;
            }
            else if (_uPubExp <= 0xFF'FFu)
            {
                return 2;
            }
            else if (_uPubExp <= 0xFF'FF'FFu)
            {
                return 3;
            }
            else
            {
                return 4;
            }
        }

        // CNG 的 RSA 密钥上限为 16384 位（2048 字节）。
        // 限制该值同时保证 RsaModPow 内 scratch limb 计数不会发生 ULONG 溢出。
        static constexpr ULONG kRsaMaxModulusBytes = 2048;

        /// <summary>
        /// 计算 Montgomery 乘法所需的 -n^-1 mod 2^32。
        /// 仅供 RsaModPow 内部使用，要求 _uModulusLow（n 的最低位 limb）为奇数。
        /// </summary>
        /// <param name="_uModulusLow">模数 n 的最低位 32 位 limb，必须为奇数。</param>
        /// <returns>满足 n * result ≡ -1 (mod 2^32) 的 32 位值。</returns>
        static ULONG __fastcall RsaMontgomeryLowInv(_In_ ULONG _uModulusLow) noexcept
        {
            // n 为奇数，x = 1 已满足 n*x ≡ 1 (mod 2)；牛顿迭代 x = x * (2 - n*x) 每次使正确位数翻倍，
            // 1 -> 2 -> 4 -> 8 -> 16 -> 32，共需 5 轮。
            ULONG _uInv = 1;
            for (ULONG _i = 0; _i != 5; ++_i)
            {
                _uInv *= 2u - _uModulusLow * _uInv;
            }
            // Montgomery 乘法需要的是 -n^-1 mod 2^32
            return 0u - _uInv;
        }

        /// <summary>
        /// 将 (high << (32 * _cLimbs)) + value 归约到 [0, modulus) 并原地写回 value。
        /// 要求入参值小于 2 * modulus，因此最多只需减去一次 modulus。
        /// </summary>
        /// <param name="_pValue">输入输出 limb 数组（小端序），长度 _cLimbs。</param>
        /// <param name="_pModulus">奇数模数的 limb 数组，长度 _cLimbs。</param>
        /// <param name="_cLimbs">limb 个数，必须 &gt;= 1。</param>
        /// <param name="_uHigh">超出 32 * _cLimbs 位的高位，来自 CIOS/倍加算法的进位（0 或 1）。</param>
        /// <remarks>使用掩码选择而非分支比较，避免归约结果影响分支预测。</remarks>
        static void __fastcall RsaReduceInPlace(
            _Inout_updates_(_cLimbs) ULONG* _pValue,
            _In_reads_(_cLimbs) const ULONG* _pModulus,
            _In_ ULONG _cLimbs,
            _In_ ULONG _uHigh) noexcept
        {
            // 先只算借位，不写回，用于常数时间选择是否减去 modulus
            ULONG _uBorrow = 0;
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                const ULONG64 _uDiff = (ULONG64)_pValue[_i] - _pModulus[_i] - _uBorrow;
                _uBorrow = (ULONG)(_uDiff >> 63);
            }

            // CIOS 与倍加算法保证待归约值 < 2 * modulus，因此最多减一次；
            // _uHigh 为超出 32 * _cLimbs 位的高位，一旦非零则必然 >= modulus。
            const ULONG _uMask = 0u - (ULONG)((_uHigh | (_uBorrow ^ 1u)) != 0);
            const ULONG _uInvMask = ~_uMask;

            _uBorrow = 0;
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                const ULONG64 _uDiff = (ULONG64)_pValue[_i] - _pModulus[_i] - _uBorrow;
                _uBorrow = (ULONG)(_uDiff >> 63);
                _pValue[_i] = ((ULONG)_uDiff & _uMask) | (_pValue[_i] & _uInvMask);
            }
        }

        /// <summary>
        /// CIOS（Coarsely Integrated Operand Scanning）Montgomery 乘法：
        /// 计算 _pOutput = _pA * _pB * R^-1 mod modulus，R = 2^(32 * _cLimbs)。
        /// 要求 _pA、_pB 均小于 modulus。
        /// </summary>
        /// <param name="_pOutput">输出 limb 数组，长度 _cLimbs；允许与 _pA 或 _pB 重叠，但不得与 _pModulus 重叠。</param>
        /// <param name="_pA">乘数 A，长度 _cLimbs。</param>
        /// <param name="_pB">乘数 B，长度 _cLimbs。</param>
        /// <param name="_pModulus">奇数模数，长度 _cLimbs。</param>
        /// <param name="_cLimbs">limb 个数，必须 &gt;= 1。</param>
        /// <param name="_uModulusLowInv">由 RsaMontgomeryLowInv 计算的 -n^-1 mod 2^32。</param>
        /// <param name="_pT">临时缓冲，长度至少 _cLimbs + 2，不得与输入输出重叠。</param>
        static void __fastcall RsaMontgomeryMultiply(
            _Out_writes_(_cLimbs) ULONG* _pOutput,
            _In_reads_(_cLimbs) const ULONG* _pA,
            _In_reads_(_cLimbs) const ULONG* _pB,
            _In_reads_(_cLimbs) const ULONG* _pModulus,
            _In_ ULONG _cLimbs,
            _In_ ULONG _uModulusLowInv,
            _Out_writes_(_cLimbs + 2) ULONG* _pT) noexcept
        {
            // 临时量 _pT 需要 _cLimbs + 2 个 limb 以容纳最高位进位
            memset(_pT, 0, sizeof(ULONG) * (_cLimbs + 2));

            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                const ULONG _uB = _pB[_i];

                ULONG64 _uCarry = 0;
                for (ULONG _j = 0; _j != _cLimbs; ++_j)
                {
                    _uCarry += (ULONG64)_pT[_j] + (ULONG64)_pA[_j] * _uB;
                    _pT[_j] = (ULONG)_uCarry;
                    _uCarry >>= 32;
                }
                _uCarry += _pT[_cLimbs];
                _pT[_cLimbs] = (ULONG)_uCarry;
                _pT[_cLimbs + 1] = (ULONG)(_uCarry >> 32);

                // m = T[0] * n0' mod 2^32，使 T + m * n 的低 32 位恰好抵消为 0
                const ULONG _uM = _pT[0] * _uModulusLowInv;
                _uCarry = (ULONG64)_pT[0] + (ULONG64)_uM * _pModulus[0];
                for (ULONG _j = 1; _j != _cLimbs; ++_j)
                {
                    _uCarry >>= 32;
                    _uCarry += (ULONG64)_pT[_j] + (ULONG64)_uM * _pModulus[_j];
                    _pT[_j - 1] = (ULONG)_uCarry;
                }
                _uCarry >>= 32;
                _uCarry += _pT[_cLimbs];
                _pT[_cLimbs - 1] = (ULONG)_uCarry;
                _pT[_cLimbs] = _pT[_cLimbs + 1] + (ULONG)(_uCarry >> 32);
                _pT[_cLimbs + 1] = 0;
            }

            const ULONG _uHigh = _pT[_cLimbs];
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                _pOutput[_i] = _pT[_i];
            }
            RsaReduceInPlace(_pOutput, _pModulus, _cLimbs, _uHigh);
        }

        /// <summary>
        /// 计算 value = (2 * value) mod modulus，原地更新。
        /// </summary>
        /// <param name="_pValue">输入输出 limb 数组，长度 _cLimbs，要求入参小于 modulus。</param>
        /// <param name="_pModulus">奇数模数，长度 _cLimbs。</param>
        /// <param name="_cLimbs">limb 个数，必须 &gt;= 1。</param>
        static void __fastcall RsaMontgomeryDoubleMod(
            _Inout_updates_(_cLimbs) ULONG* _pValue,
            _In_reads_(_cLimbs) const ULONG* _pModulus,
            _In_ ULONG _cLimbs) noexcept
        {
            ULONG64 _uCarry = 0;
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                _uCarry += (ULONG64)_pValue[_i] << 1;
                _pValue[_i] = (ULONG)_uCarry;
                _uCarry >>= 32;
            }
            RsaReduceInPlace(_pValue, _pModulus, _cLimbs, (ULONG)_uCarry);
        }

        /// <summary>
        /// 当 _uBit 为 1 时交换 _pA 与 _pB 的内容，为 0 时保持不变（掩码实现，无数据相关分支）。
        /// </summary>
        /// <param name="_pA">第一个 limb 数组，长度 _cLimbs。</param>
        /// <param name="_pB">第二个 limb 数组，长度 _cLimbs。</param>
        /// <param name="_cLimbs">limb 个数。</param>
        /// <param name="_uBit">选择位，仅使用最低位。</param>
        static void __fastcall RsaConditionalSwap(
            _Inout_updates_(_cLimbs) ULONG* _pA,
            _Inout_updates_(_cLimbs) ULONG* _pB,
            _In_ ULONG _cLimbs,
            _In_ ULONG _uBit) noexcept
        {
            // _uBit 仅取 0 或 1，扩展为全 0 / 全 1 掩码，避免数据相关分支泄漏指数位
            const ULONG _uMask = 0u - (_uBit & 1u);
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                const ULONG _uDiff = (_pA[_i] ^ _pB[_i]) & _uMask;
                _pA[_i] ^= _uDiff;
                _pB[_i] ^= _uDiff;
            }
        }

        /// <summary>
        /// 将大端字节序数据转换为小端序 limb 数组（limb[0] 为最低 32 位）。
        /// </summary>
        /// <param name="_pLimbs">输出 limb 数组，长度 _cLimbs。</param>
        /// <param name="_pData">输入大端字节数据，长度 _cLimbs * 4。</param>
        /// <param name="_cLimbs">limb 个数。</param>
        static void __fastcall RsaLoadBeLimbs(
            _Out_writes_(_cLimbs) ULONG* _pLimbs,
            _In_reads_bytes_(_cLimbs * sizeof(ULONG)) const BYTE* _pData,
            _In_ ULONG _cLimbs) noexcept
        {
            // 大端字节序 -> 小端 limb 数组：limb[0] 对应数据末尾的 4 字节
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                const BYTE* _p = _pData + (_cLimbs - 1 - _i) * sizeof(ULONG);
                _pLimbs[_i] = ((ULONG)_p[0] << 24)
                    | ((ULONG)_p[1] << 16)
                    | ((ULONG)_p[2] << 8)
                    | (ULONG)_p[3];
            }
        }

        /// <summary>
        /// 将小端序 limb 数组转换为大端字节序数据。
        /// </summary>
        /// <param name="_pData">输出大端字节数据，长度 _cLimbs * 4。</param>
        /// <param name="_pLimbs">输入 limb 数组，长度 _cLimbs。</param>
        /// <param name="_cLimbs">limb 个数。</param>
        static void __fastcall RsaStoreBeLimbs(
            _Out_writes_bytes_(_cLimbs * sizeof(ULONG)) BYTE* _pData,
            _In_reads_(_cLimbs) const ULONG* _pLimbs,
            _In_ ULONG _cLimbs) noexcept
        {
            for (ULONG _i = 0; _i != _cLimbs; ++_i)
            {
                BYTE* _p = _pData + (_cLimbs - 1 - _i) * sizeof(ULONG);
                const ULONG _uValue = _pLimbs[_i];
                _p[0] = (BYTE)(_uValue >> 24);
                _p[1] = (BYTE)(_uValue >> 16);
                _p[2] = (BYTE)(_uValue >> 8);
                _p[3] = (BYTE)_uValue;
            }
        }

        /// <summary>
        /// 比较两个等长大端无符号整数。
        /// </summary>
        /// <param name="_pLeft">左操作数，大端序，长度 _cbData。</param>
        /// <param name="_pRight">右操作数，大端序，长度 _cbData。</param>
        /// <param name="_cbData">字节数。</param>
        /// <returns>_pLeft 小于 _pRight 返回 -1；相等返回 0；大于返回 1。</returns>
        static int __fastcall RsaCompareBe(
            _In_reads_bytes_(_cbData) const BYTE* _pLeft,
            _In_reads_bytes_(_cbData) const BYTE* _pRight,
            _In_ ULONG _cbData) noexcept
        {
            for (ULONG _i = 0; _i != _cbData; ++_i)
            {
                if (_pLeft[_i] != _pRight[_i])
                {
                    return _pLeft[_i] < _pRight[_i] ? -1 : 1;
                }
            }
            return 0;
        }

        /// <summary>
        /// 计算 RSA 无填充模幂 base^exponent mod modulus，输入输出均为定长大端字节。
        /// 仅供 bcrypt fallback 的 BCRYPT_PAD_NONE 实现使用，不对外暴露符号。
        /// 要求 base 小于 modulus（由调用方保证，本函数不校验大小关系）。
        /// </summary>
        /// <param name="_pModulus">奇数模数，长度必须为 4 的倍数且处于 64 ~ 2048 字节（512 ~ 16384 位）。</param>
        /// <param name="_cbModulus">模数字节数，与底数/输出长度相同。</param>
        /// <param name="_pExponent">大端指数，允许前导零；_cbExponent 为 0 时可为 nullptr，代表指数 0。</param>
        /// <param name="_cbExponent">指数字节数，传 0 时结果为定长的大端 1。</param>
        /// <param name="_pBase">大端底数，长度等于 _cbModulus。</param>
        /// <param name="_pOutput">大端结果，长度等于 _cbModulus；允许与 _pBase/_pModulus/_pExponent 重叠（内部先复制输入）。</param>
        /// <returns>
        ///   STATUS_SUCCESS：成功，输出恒为 _cbModulus 字节的大端结果。
        ///   STATUS_INVALID_PARAMETER：指针为空、模长非法或模数为偶数。
        ///   STATUS_NO_MEMORY：临时缓冲区分配失败。
        /// </returns>
        /// <remarks>
        ///   无全局状态，可在任意线程并发调用；内部 scratch 在返回前 SecureZeroMemory 清理。
        ///   使用 Montgomery 阶梯 + 掩码条件交换，指数位不参与分支与内存寻址，
        ///   但不保证底层乘法器的指令延迟完全常数时间，高安全场景请使用原生 CNG。
        /// </remarks>
        static NTSTATUS __fastcall RsaModPow(
            _In_reads_bytes_(_cbModulus) const BYTE* _pModulus,
            _In_ ULONG _cbModulus,
            _In_reads_bytes_opt_(_cbExponent) const BYTE* _pExponent,
            _In_ ULONG _cbExponent,
            _In_reads_bytes_(_cbModulus) const BYTE* _pBase,
            _Out_writes_bytes_(_cbModulus) BYTE* _pOutput) noexcept
        {
            if (_pModulus == nullptr || _pBase == nullptr || _pOutput == nullptr)
            {
                return STATUS_INVALID_PARAMETER;
            }
            if (_pExponent == nullptr && _cbExponent != 0)
            {
                return STATUS_INVALID_PARAMETER;
            }
            // 模长必须为 32 位 limb 的整数倍，且处于 CNG 支持的 512 ~ 16384 位区间
            if (_cbModulus < 64 || (_cbModulus & 3u) != 0 || _cbModulus > kRsaMaxModulusBytes)
            {
                return STATUS_INVALID_PARAMETER;
            }

            const ULONG _cLimbs = _cbModulus / sizeof(ULONG);

            // scratch 布局：n(L) | r0(L) | r1(L) | base(L) | one(L) | R2(L) | t(L+2)
            const ULONG _cScratchLimbs = _cLimbs * 7 + 2;
            auto _pScratch = reinterpret_cast<ULONG*>(_malloca(_cScratchLimbs * sizeof(ULONG)));
            if (_pScratch == nullptr)
            {
                return STATUS_NO_MEMORY;
            }

            ULONG* _pN = _pScratch;
            ULONG* _pR0 = _pN + _cLimbs;
            ULONG* _pR1 = _pR0 + _cLimbs;
            ULONG* _pBaseLimbs = _pR1 + _cLimbs;
            ULONG* _pOne = _pBaseLimbs + _cLimbs;
            ULONG* _pR2 = _pOne + _cLimbs;
            ULONG* _pT = _pR2 + _cLimbs;

            NTSTATUS _Status = STATUS_SUCCESS;

            do
            {
                RsaLoadBeLimbs(_pN, _pModulus, _cLimbs);
                if ((_pN[0] & 1u) == 0)
                {
                    _Status = STATUS_INVALID_PARAMETER;
                    break;
                }

                RsaLoadBeLimbs(_pBaseLimbs, _pBase, _cLimbs);

                const ULONG _uModulusLowInv = RsaMontgomeryLowInv(_pN[0]);

                // R2 = (2^(32 * _cLimbs))^2 mod n = 2^(64 * _cLimbs) mod n：
                // 从 1 开始连续做 64 * _cLimbs 次模 n 倍加（每次乘 2）。
                memset(_pR2, 0, sizeof(ULONG) * _cLimbs);
                _pR2[0] = 1;
                for (ULONG _i = 0; _i != 64u * _cLimbs; ++_i)
                {
                    RsaMontgomeryDoubleMod(_pR2, _pN, _cLimbs);
                }

                // one = 1 的 Montgomery 表示（R mod n），作为阶梯初值
                memset(_pOne, 0, sizeof(ULONG) * _cLimbs);
                _pOne[0] = 1;
                RsaMontgomeryMultiply(_pOne, _pOne, _pR2, _pN, _cLimbs, _uModulusLowInv, _pT);
                memcpy(_pR0, _pOne, sizeof(ULONG) * _cLimbs);

                // 将底数转换到 Montgomery 域
                RsaMontgomeryMultiply(_pBaseLimbs, _pBaseLimbs, _pR2, _pN, _cLimbs, _uModulusLowInv, _pT);
                memcpy(_pR1, _pBaseLimbs, sizeof(ULONG) * _cLimbs);

                // 还原 normal 域常量 1，供最后退出 Montgomery 域使用
                memset(_pOne, 0, sizeof(ULONG) * _cLimbs);
                _pOne[0] = 1;

                // Montgomery 阶梯：每比特固定 2 次模乘 + 2 次条件交换，与指数位取值无关。
                // 不跳过前导零，保证指数位不影响内存访问与分支形状。
                for (ULONG _i = 0; _i != _cbExponent; ++_i)
                {
                    const BYTE _bExponent = _pExponent[_i];
                    for (ULONG _b = 0; _b != 8; ++_b)
                    {
                        const ULONG _uBit = (ULONG)((_bExponent >> (7 - _b)) & 1u);
                        RsaConditionalSwap(_pR0, _pR1, _cLimbs, _uBit);
                        RsaMontgomeryMultiply(_pR1, _pR0, _pR1, _pN, _cLimbs, _uModulusLowInv, _pT);
                        RsaMontgomeryMultiply(_pR0, _pR0, _pR0, _pN, _cLimbs, _uModulusLowInv, _pT);
                        RsaConditionalSwap(_pR0, _pR1, _cLimbs, _uBit);
                    }
                }

                // 退出 Montgomery 域：MontMul(r0, 1) = r0 * R^-1 = base^exponent mod n
                RsaMontgomeryMultiply(_pR0, _pR0, _pOne, _pN, _cLimbs, _uModulusLowInv, _pT);

                RsaStoreBeLimbs(_pOutput, _pR0, _cLimbs);
            } while (false);

            SecureZeroMemory(_pScratch, _cScratchLimbs * sizeof(ULONG));
            _freea(_pScratch);
            return _Status;
        }

        static bool __fastcall TryGetHashAlgInfo(
            _In_opt_z_ LPCWSTR _szHashAlgId,
            _Out_ ALG_ID* _puAlgId,
            _Out_opt_ ULONG* _pcbHash) noexcept
        {
            if (_szHashAlgId == nullptr || _puAlgId == nullptr)
            {
                return false;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_MD2_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_MD2;
                if (_pcbHash)
                {
                    *_pcbHash = 16;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_MD4_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_MD4;
                if (_pcbHash)
                {
                    *_pcbHash = 16;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_MD5_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_MD5;
                if (_pcbHash)
                {
                    *_pcbHash = 16;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_SHA1_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_SHA1;
                if (_pcbHash)
                {
                    *_pcbHash = 20;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_SHA256_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_SHA_256;
                if (_pcbHash)
                {
                    *_pcbHash = 32;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_SHA384_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_SHA_384;
                if (_pcbHash)
                {
                    *_pcbHash = 48;
                }
                return true;
            }

            if (StringCompareIgnoreCaseByAscii(_szHashAlgId, BCRYPT_SHA512_ALGORITHM, -1) == 0)
            {
                *_puAlgId = CALG_SHA_512;
                if (_pcbHash)
                {
                    *_pcbHash = 64;
                }
                return true;
            }

            return false;
        }

        struct _BCRYPT_RSAFULLPRIVATE_BLOB : public BCRYPT_RSAKEY_BLOB
        {
            // BYTE PublicExponent[cbPublicExp]; Big-endian.
            // BYTE Modulus[cbModulus]; Big-endian.
            // BYTE Prime1[cbPrime1]; Big-endian.
            // BYTE Prime2[cbPrime2]; Big-endian.
            // BYTE Exponent1[cbPrime1]; Big-endian.
            // BYTE Exponent2[cbPrime2]; Big-endian.
            // BYTE Coefficient[cbPrime1]; Big-endian.
            // BYTE PrivateExponent[cbModulus]; Big-endian.
        };

        struct _BCRYPT_RSAPRIVATE_BLOB : public BCRYPT_RSAKEY_BLOB
        {
            // BYTE PublicExponent[cbPublicExp]; Big-endian.
            // 28 max
            // BYTE Modulus[cbModulus]; Big-endian.
            // BYTE Prime1[cbPrime1]; Big-endian.
            // BYTE Prime2[cbPrime2]; Big-endian.
        };

        struct _BCRYPT_RSAPUBLIC_BLOB : public BCRYPT_RSAKEY_BLOB
        {
            // BYTE PublicExponent[cbPublicExp]; Big-endian.
            // BYTE Modulus[cbModulus]; Big-endian.
        };

        struct _PRIVATEKEYBLOB
            : public PUBLICKEYSTRUC
            , public RSAPUBKEY
        {
            // 20
            // BYTE modulus[bitlen / 8]; little endian
            // BYTE prime1[bitlen / 16]; little endian
            // BYTE prime2[bitlen / 16]; little endian
            // BYTE exponent1[bitlen / 16]; little endian
            // BYTE exponent2[bitlen / 16]; little endian
            // BYTE coefficient[bitlen / 16]; little endian
            // BYTE privateExponent[bitlen / 8]; little endian

            template<typename Type>
            Type* __fastcall To(_Inout_ ULONG* _pcbResult);

            /// <summary>
            /// 将 _PRIVATEKEYBLOB 结构体原地转换为 _BCRYPT_RSAPRIVATE_BLOB 结构
            /// </summary>
            /// <param name="_pcbResult"></param>
            /// <returns></returns>
            template<>
            _BCRYPT_RSAPRIVATE_BLOB* __fastcall To<_BCRYPT_RSAPRIVATE_BLOB>(_Inout_ ULONG* _pcbResult)
            {
#ifdef _DEBUG
                if (UFIELD_OFFSET(_PRIVATEKEYBLOB, magic) < UFIELD_OFFSET(_BCRYPT_RSAPRIVATE_BLOB, Magic))
                {
                    __debugbreak();
                }
#endif
                _BCRYPT_RSAPRIVATE_BLOB _Header;
                _Header.Magic = BCRYPT_RSAPRIVATE_MAGIC;
                _Header.BitLength = bitlen;
                _Header.cbPublicExp = GetBCryptPublicExpLength(pubexp);
                _Header.cbModulus = bitlen / 8;
                _Header.cbPrime1 = _Header.cbPrime2 = bitlen / 16;

                const auto _cbIn = *_pcbResult;
                const ULONG _cbOutResult = sizeof(_BCRYPT_RSAPRIVATE_BLOB) + _Header.cbPublicExp + bitlen / 4;
                *_pcbResult = _cbOutResult;
                if (_cbIn < _cbOutResult)
                {
                    return nullptr;
                }

                auto _pOut = (BYTE*)this + _cbOutResult;
                auto _pIn = (const BYTE*)this + sizeof(_PRIVATEKEYBLOB) + bitlen / 16 * 9;

                // 防止泄漏，全部重置为 0
                // privateExponent
                // coefficient
                // exponent2
                // exponent1
                memset(PBYTE(this) + sizeof(_PRIVATEKEYBLOB) + bitlen / 4, 0, bitlen / 16 * 5);

                // prime2
                _pOut -= _Header.cbPrime2;
                _pIn -= _Header.cbPrime2;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime2);

                // prime1
                _pOut -= _Header.cbPrime1;
                _pIn -= _Header.cbPrime1;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime1);

                // modulus
                _pOut -= _Header.cbModulus;
                _pIn -= _Header.cbModulus;
                MoveAndReverse(_pOut, _pIn, _Header.cbModulus);

                // PublicExponent
                MoveAndReverse(PBYTE(this) + sizeof(_BCRYPT_RSAPRIVATE_BLOB), (const BYTE*)&pubexp, _Header.cbPublicExp);

                memcpy(this, &_Header, sizeof(_Header));
                return (_BCRYPT_RSAPRIVATE_BLOB*)this;
            }
            
            template<>
            _BCRYPT_RSAFULLPRIVATE_BLOB* __fastcall To<_BCRYPT_RSAFULLPRIVATE_BLOB>(_Inout_ ULONG* _pcbResult)
            {
                _BCRYPT_RSAFULLPRIVATE_BLOB _Header;
                _Header.Magic = BCRYPT_RSAFULLPRIVATE_MAGIC;
                _Header.BitLength = bitlen;
                _Header.cbPublicExp = GetBCryptPublicExpLength(pubexp);
                _Header.cbModulus = bitlen / 8;
                _Header.cbPrime1 = _Header.cbPrime2 = bitlen / 16;

                const auto _cbIn = *_pcbResult;
                const ULONG _cbOutResult = sizeof(_BCRYPT_RSAPRIVATE_BLOB) + _Header.cbPublicExp + bitlen / 16 * 9;
                *_pcbResult = _cbOutResult;
                if (_cbIn < _cbOutResult)
                {
                    return nullptr;
                }
                auto _pOut = PBYTE(this) + _cbOutResult;
                auto _pIn = PBYTE(this) + sizeof(_PRIVATEKEYBLOB) + bitlen / 16 * 9;

                // PrivateExponent
                _pIn -= _Header.cbModulus;
                _pOut -= _Header.cbModulus;
                MoveAndReverse(_pOut, _pIn, _Header.cbModulus);

                // Coefficient
                _pIn -= _Header.cbPrime1;
                _pOut -= _Header.cbPrime1;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime1);

                // Exponent2
                _pIn -= _Header.cbPrime2;
                _pOut -= _Header.cbPrime2;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime2);

                // Exponent1
                _pIn -= _Header.cbPrime1;
                _pOut -= _Header.cbPrime1;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime1);

                // Prime2
                _pIn -= _Header.cbPrime2;
                _pOut -= _Header.cbPrime2;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime2);

                // Prime1
                _pIn -= _Header.cbPrime1;
                _pOut -= _Header.cbPrime1;
                MoveAndReverse(_pOut, _pIn, _Header.cbPrime1);

                // Modulus
                _pIn -= _Header.cbModulus;
                _pOut -= _Header.cbModulus;
                MoveAndReverse(_pOut, _pIn, _Header.cbModulus);

                // PublicExponent
                MoveAndReverse(PBYTE(this) + sizeof(_BCRYPT_RSAFULLPRIVATE_BLOB), PBYTE(&pubexp), _Header.cbPublicExp);

                memcpy(this, &_Header, sizeof(_Header));
                return (_BCRYPT_RSAFULLPRIVATE_BLOB*)this;
            }
        };

        struct _PUBLICKEYBLOB
            : public PUBLICKEYSTRUC
            , public RSAPUBKEY
        {
            // BYTE modulus[bitlen/8]; little endian

            template<typename Type>
            Type* __fastcall To(_Inout_ ULONG* _pcbResult);

            template<>
            _BCRYPT_RSAPUBLIC_BLOB* To<_BCRYPT_RSAPUBLIC_BLOB>(_Inout_ ULONG* _pcbResult)
            {
                _BCRYPT_RSAPUBLIC_BLOB _Header;
                _Header.Magic = BCRYPT_RSAPUBLIC_MAGIC;
                _Header.BitLength = bitlen;
                _Header.cbPublicExp = GetBCryptPublicExpLength(pubexp);
                _Header.cbModulus = bitlen / 8;
                _Header.cbPrime1 = _Header.cbPrime2 = 0;

                const auto _cbIn = *_pcbResult;
                const ULONG _cbOutResult = sizeof(_BCRYPT_RSAPUBLIC_BLOB) + _Header.cbPublicExp + _Header.cbModulus;
                *_pcbResult = _cbOutResult;
                if (_cbIn < _cbOutResult)
                {
                    *_pcbResult = _cbOutResult;
                    return nullptr;
                }

                // Modulus
                MoveAndReverse(PBYTE(this) + sizeof(_BCRYPT_RSAPUBLIC_BLOB) + _Header.cbPublicExp, PBYTE(this + 1), _Header.cbModulus);

                // PublicExponent
                MoveAndReverse(PBYTE(this) + sizeof(_BCRYPT_RSAPUBLIC_BLOB), PBYTE(&pubexp), _Header.cbPublicExp);

                memcpy(this, &_Header, sizeof(_Header));
                return (_BCRYPT_RSAPUBLIC_BLOB*)this;
            }
        };

        struct BCryptHash;
        struct BCryptAlgorithm;
        struct BCryptKey;
        struct BCryptMapItem;
        typedef NTSTATUS(__fastcall* OpenAlgorithmProviderType)(
            _In_     const BCryptMapItem* _pCryptMapItem,
            _In_     ULONG              _fFlags,
            _Outptr_ BCryptAlgorithm** _ppAlgorithm);

        struct BCryptMapItem
        {
            LPCWSTR szProvider;
            LPCWSTR szAlgName;
            DWORD cbAlgId;
            DWORD uProvType;
            DWORD uAlgId;
            OpenAlgorithmProviderType pfnOpenAlgorithmProviderType;

            template<DWORD _cchAlgId>
            constexpr BCryptMapItem(const wchar_t (&_szAlgName)[_cchAlgId], LPCWSTR _szProvider, DWORD _uProvType, DWORD _uAlgId, OpenAlgorithmProviderType _pOpenAlgorithmProvider)
                : szProvider(_szProvider)
                , szAlgName(_szAlgName)
                , cbAlgId(sizeof(_szAlgName))
                , uProvType(_uProvType)
                , uAlgId(_uAlgId)
                , pfnOpenAlgorithmProviderType(_pOpenAlgorithmProvider)
            {
            }
        };

        enum class BCryptObjectType
        {
            None,
            Algorithm,
            Hash,
            Key,
        };

        class BCryptObject : public internal::CppAlloc
        {
            static constexpr auto kBCryptObjectMagic = 0x998u;

            DWORD uMagic = kBCryptObjectMagic;
            ULONG uRef = 1u;

        public:
            BCryptObjectType eType = BCryptObjectType::None;
            bool bCanFree = true;

            BCryptObject(BCryptObjectType _eType)
                : eType(_eType)
            {
            }

            virtual ~BCryptObject()
            {
                // 故意修改，便于 IsBCrypyAlgHandle 时判断有效性。
                uMagic = 0;
            }

            bool IsValid() const
            {
                return uMagic == kBCryptObjectMagic;
            }

            BCryptObjectType GetClass() const
            {
                return eType;
            }

            bool IsAlgorithm() const
            {
                return eType == BCryptObjectType::Algorithm;
            }

            bool IsHash() const
            {
                return eType == BCryptObjectType::Hash;
            }
            
            bool IsKey()
            {
                return eType == BCryptObjectType::Key;
            }

            void AddRef()
            {
                InterlockedIncrement(&uRef);
            }

            void Release()
            {
                if (InterlockedDecrement(&uRef) == 0)
                {
                    this->~BCryptObject();
                    if (bCanFree)
                    {
                        const auto _hProcessHeap = ((TEB*)NtCurrentTeb())->ProcessEnvironmentBlock->ProcessHeap;
                        HeapFree(_hProcessHeap, 0, this);
                    }
                }
            }

            virtual NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) = 0;

            virtual NTSTATUS WINAPI SetProperty(
                _In_z_                  LPCWSTR _szProperty,
                _In_reads_bytes_(_cbInput)    PUCHAR   _pInput,
                _In_                    ULONG   _cbInput,
                _In_                    ULONG   _fFlags) = 0;
        };

        struct BCryptAlgorithm : public BCryptObject
        {
            const BCryptMapItem* pMapItem = nullptr;
            HCRYPTPROV hProv = NULL;
            ULONG fOpenAlgorithmFlags = 0;
            DWORD uCryptMode = 0;
            DWORD uEffectiveKeyBitCount = 0;

            BCryptAlgorithm()
                : BCryptObject(BCryptObjectType::Algorithm)
            {
            }

            ~BCryptAlgorithm()
            {
                if (hProv)
                    CryptReleaseContext(hProv, 0);
            }

            bool IsRng() const
            {
                return pMapItem->uAlgId == 0;
            }

            virtual bool IsPairAlgorithm() const
            {
                return false;
            }

            bool CanCreateHash() const
            {
                return GET_ALG_CLASS(pMapItem->uAlgId) == ALG_CLASS_HASH;
            }

            DWORD __fastcall GetHashLength() const
            {
                constexpr auto kByteBits = 32 / sizeof(UINT32);

                switch (pMapItem->uAlgId)
                {
                case CALG_MD2:
                    return 128 / kByteBits;
                    break;
                case CALG_MD4:
                    return 128 / kByteBits;
                    break;
                case CALG_MD5:
                    return 128 / kByteBits;
                    break;
                case CALG_SHA1:
                    return 160 / kByteBits;
                    break;
                case CALG_SHA_256:
                    return 256 / kByteBits;
                    break;
                case CALG_SHA_384:
                    return 384 / kByteBits;
                    break;
                case CALG_SHA_512:
                    return 512 / kByteBits;
                    break;
                default:
                    return 0;
                    break;
                }
            }
            
            DWORD __fastcall GetHashBlockLength() const
            {
                constexpr auto kByteBits = 32 / sizeof(UINT32);

                switch (pMapItem->uAlgId)
                {
                case CALG_MD2:
                    return 128 / kByteBits;
                    break;
                case CALG_MD4:
                    return 256 / kByteBits;
                    break;
                case CALG_MD5:
                    return 512 / kByteBits;
                    break;
                case CALG_SHA1:
                    return 512 / kByteBits;
                    break;
                case CALG_SHA_256:
                    return 512 / kByteBits;
                    break;
                case CALG_SHA_384:
                    return 1088 / kByteBits;
                    break;
                case CALG_SHA_512:
                    return 1024 / kByteBits;
                    break;
                default:
                    return 0;
                    break;
                }
            }

            static NTSTATUS __fastcall CryptoErrorToNTStatus(LSTATUS _lCryptoError) noexcept
            {
                switch (_lCryptoError)
                {
                case NTE_BAD_DATA:
                    return STATUS_INVALID_BUFFER_SIZE;
                case ERROR_INVALID_HANDLE:
                case NTE_BAD_HASH:
                    return STATUS_INVALID_HANDLE;
                case NTE_BAD_ALGID:
                    return STATUS_NOT_SUPPORTED;
                case NTE_NO_MEMORY:
                    return STATUS_NO_MEMORY;
                case ERROR_MORE_DATA:
                    return STATUS_BUFFER_TOO_SMALL;
                default:
                    return STATUS_INVALID_PARAMETER;
                }
            }

            NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_ALGORITHM_NAME, pszProperty, -1) == 0)
                {
                    *pcbResult = pMapItem->cbAlgId;
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < pMapItem->cbAlgId)
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    memcpy(pbOutput, pMapItem->szAlgName, pMapItem->cbAlgId);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_PROVIDER_HANDLE, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(BCRYPT_ALG_HANDLE);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(BCRYPT_ALG_HANDLE))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<BCRYPT_ALG_HANDLE*>(pbOutput) = this;
                    return STATUS_SUCCESS;
                }

                return STATUS_NOT_SUPPORTED;
            }

            NTSTATUS WINAPI SetProperty(
                _In_z_                  LPCWSTR _szProperty,
                _In_reads_bytes_(_cbInput)    PUCHAR   _pInput,
                _In_                    ULONG   _cbInput,
                _In_                    ULONG   _fFlags) override
            {
                return STATUS_NOT_SUPPORTED;
            }

            virtual NTSTATUS WINAPI CreateHash(
                _Outptr_                                 BCryptHash** ppHash,
                _Out_writes_bytes_all_opt_(cbHashObject) PUCHAR   pbHashObject,
                _In_                                     ULONG   cbHashObject,
                _In_reads_bytes_opt_(cbSecret)           PUCHAR   pbSecret,   // optional
                _In_                                     ULONG   cbSecret,   // optional
                _In_                                     ULONG   dwFlags)
            {
                return STATUS_NOT_SUPPORTED;
            }

            virtual NTSTATUS WINAPI GenerateSymmetricKey(
                _Out_                               BCryptKey**_ppKey,
                _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pbKeyObject,
                _In_                                ULONG   _cbKeyObject,
                _In_reads_bytes_(_cbSecret)               PUCHAR   _pbSecret,
                _In_                                ULONG   _cbSecret,
                _In_                                ULONG   _fFlags)
            {
                return STATUS_NOT_SUPPORTED;
            }

            virtual NTSTATUS WINAPI ImportKey(
                _In_opt_                            BCryptKey* _pImportKey,
                _In_z_                              LPCWSTR _szBlobType,
                _Out_                               BCryptKey** _ppKey,
                _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pKeyObject,
                _In_                                ULONG   _cbKeyObject,
                _In_reads_bytes_(_cbInput)                PUCHAR   _pInput,
                _In_                                ULONG   _cbInput,
                _In_                                ULONG   _fFlags
                )
            {
                return STATUS_NOT_SUPPORTED;
            }
        };

        template<typename BCryptAlgorithmType>
        struct BCryptAlgorithmByCryptoAPI : BCryptAlgorithm
        {
            static NTSTATUS __fastcall Create(_In_ const BCryptMapItem* _pMapItem, _In_ ULONG _fOpenAlgorithmFlags, _Outptr_ BCryptAlgorithm** _ppAlgorithm)
            {
                *_ppAlgorithm = nullptr;

                HCRYPTPROV _hProv;
                do
                {
                    if (_pMapItem->uProvType == PROV_RSA_FULL || _pMapItem->uProvType == PROV_RSA_AES)
                    {
                        // Windows XP SP3才支持 MS_ENH_RSA_AES_PROV_XP_W
                        const auto _szEnhRsaAesProvider = internal::GetSystemVersion() < internal::MakeVersion(6, 0) ? MS_ENH_RSA_AES_PROV_XP_W : MS_ENH_RSA_AES_PROV_W;
                        if (CryptAcquireContextW(&_hProv, nullptr, _szEnhRsaAesProvider, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
                        {
                            break;
                        }

                        if (CryptAcquireContextW(&_hProv, nullptr, _szEnhRsaAesProvider, PROV_RSA_AES, CRYPT_NEWKEYSET))
                        {
                            break;
                        }
                    }

                    if (CryptAcquireContextW(&_hProv, nullptr, _pMapItem->szProvider, _pMapItem->uProvType, CRYPT_VERIFYCONTEXT))
                        break;

                    if (CryptAcquireContextW(&_hProv, nullptr, _pMapItem->szProvider, _pMapItem->uProvType, CRYPT_NEWKEYSET))
                        break;
                    
                    return STATUS_INVALID_PARAMETER;
                } while (false);

                const auto _hProcessHeap = ((TEB*)NtCurrentTeb())->ProcessEnvironmentBlock->ProcessHeap;
                auto _pBCryptAlgorithm = (BCryptAlgorithmType*)HeapAlloc(_hProcessHeap, 0, sizeof(BCryptAlgorithmType));
                if (!_pBCryptAlgorithm)
                {
                    CryptReleaseContext(_hProv, 0);
                    return STATUS_NO_MEMORY;
                }

                new (_pBCryptAlgorithm) BCryptAlgorithmType();
                _pBCryptAlgorithm->pMapItem = _pMapItem;
                _pBCryptAlgorithm->hProv = _hProv;
                _pBCryptAlgorithm->fOpenAlgorithmFlags = _fOpenAlgorithmFlags;
                *_ppAlgorithm = _pBCryptAlgorithm;
                return STATUS_SUCCESS;
            }
        };

        struct BCryptHash : public BCryptObject
        {
            BCryptAlgorithm* pAlgorithm = nullptr;
            ULONG dwFlags = 0;
            HCRYPTKEY hPubKey = NULL;
            HCRYPTHASH hHash = NULL;

            BCryptHash(_In_ BCryptAlgorithm* _pAlgorithm)
                : BCryptObject(BCryptObjectType::Hash)
                , pAlgorithm(_pAlgorithm)
            {
                pAlgorithm->AddRef();
            }

            ~BCryptHash()
            {
                if(hPubKey)
                    CryptDestroyKey(hPubKey);

                if(hHash)
                    CryptDestroyHash(hHash);

                if (pAlgorithm)
                    pAlgorithm->Release();
            }

            NTSTATUS WINAPI Init(
                _In_reads_bytes_opt_(_cbSecret) PUCHAR _pbSecret,   // optional
                _In_                            ULONG  _cbSecret,   // optional
                _In_                            ULONG  _dwFlags)
            {
                if (pAlgorithm->fOpenAlgorithmFlags & BCRYPT_ALG_HANDLE_HMAC_FLAG)
                {
                    // https://learn.microsoft.com/zh-cn/windows/win32/seccrypto/example-c-program--importing-a-plaintext-key
                    struct _PLAINTEXTKEYBLOB : public BLOBHEADER
                    {
                        DWORD dwKeySize;
                        BYTE rgbKeyData[2];
                    };

                    const DWORD _cbKeyBlob = sizeof(_PLAINTEXTKEYBLOB) + _cbSecret;
                    auto _pKeyBlob = static_cast<_PLAINTEXTKEYBLOB*>(_malloca(_cbKeyBlob));
                    if (!_pKeyBlob)
                    {
                        return STATUS_NO_MEMORY;
                    }
                    _pKeyBlob->bType = PLAINTEXTKEYBLOB;
                    _pKeyBlob->bVersion = CUR_BLOB_VERSION;
                    _pKeyBlob->reserved = 0;
                    _pKeyBlob->aiKeyAlg = CALG_RC2;
                    memcpy(_pKeyBlob->rgbKeyData, _pbSecret, _cbSecret);
                    if (_cbSecret >= 2)
                    {
                        _pKeyBlob->dwKeySize = _cbSecret;
                    }
                    else
                    {
                        // 长度小于 2字节时 CryptImportKey 会失败，特殊处理一下
                        _pKeyBlob->dwKeySize = 2;
                        if (_cbSecret == 0)
                        {
                            _pKeyBlob->rgbKeyData[0] = 0;
                        }
                        _pKeyBlob->rgbKeyData[1] = 0;
                    }

                    auto _bResult = CryptImportKey(pAlgorithm->hProv, reinterpret_cast<BYTE*>(_pKeyBlob), _cbKeyBlob, NULL, CRYPT_IPSEC_HMAC_KEY, &hPubKey);
                    // 避免密钥泄漏，所以立即将内存值清空！！！
                    memset(_pKeyBlob, 0, _cbKeyBlob);
                    _freea(_pKeyBlob);

                    if (!_bResult)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (!CryptCreateHash(pAlgorithm->hProv, CALG_HMAC, hPubKey, 0, &hHash))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    HMAC_INFO _HMacInfo = { pAlgorithm->pMapItem->uAlgId };
                    if (!CryptSetHashParam(hHash, HP_HMAC_INFO, reinterpret_cast<BYTE*>(&_HMacInfo), 0))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                }
                else
                {
                    if (!CryptCreateHash(pAlgorithm->hProv, pAlgorithm->pMapItem->uAlgId, NULL, 0, &hHash))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                }

                dwFlags = _dwFlags;
                return STATUS_SUCCESS;
            }

            NTSTATUS
            WINAPI
            HashData(
                _In_reads_bytes_(cbInput)    PUCHAR   pbInput,
                _In_                    ULONG   cbInput,
                _In_                    ULONG   dwFlags)
            {
                if (!CryptHashData(hHash, pbInput, cbInput, 0))
                    return STATUS_INVALID_PARAMETER;
                return STATUS_SUCCESS;
            }

            NTSTATUS
            WINAPI
            FinishHash(
                _Out_writes_bytes_all_(cbOutput) PUCHAR   pbOutput,
                _In_                        ULONG   cbOutput,
                _In_                        ULONG   dwFlags)
            {
                const auto _cbTargetHashLength = pAlgorithm->GetHashLength();
                if (cbOutput < _cbTargetHashLength)
                {
                    return STATUS_BUFFER_TOO_SMALL;
                }
                else if (cbOutput != _cbTargetHashLength)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (!CryptGetHashParam(hHash, HP_HASHVAL, pbOutput, &cbOutput, 0))
                    return STATUS_INVALID_PARAMETER;

                return STATUS_SUCCESS;
            }

            NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_HASH_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = pAlgorithm->GetHashLength();
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_ALGORITHM_NAME, pszProperty, -1) == 0)
                {
                    *pcbResult = pAlgorithm->pMapItem->cbAlgId;
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < pAlgorithm->pMapItem->cbAlgId)
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    memcpy(pbOutput, pAlgorithm->pMapItem->szAlgName, pAlgorithm->pMapItem->cbAlgId);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_PROVIDER_HANDLE, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(BCRYPT_ALG_HANDLE);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(BCRYPT_ALG_HANDLE))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<BCRYPT_ALG_HANDLE*>(pbOutput) = pAlgorithm;
                    return STATUS_SUCCESS;
                }

                return STATUS_NOT_SUPPORTED;
            }

            NTSTATUS WINAPI SetProperty(
                _In_z_                  LPCWSTR _szProperty,
                _In_reads_bytes_(_cbInput)    PUCHAR   _pInput,
                _In_                    ULONG   _cbInput,
                _In_                    ULONG   _fFlags) override
            {
                return STATUS_NOT_SUPPORTED;
            }
        };

        struct BCryptHashAlgorithm : public BCryptAlgorithmByCryptoAPI<BCryptHashAlgorithm>
        {
            NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_OBJECT_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = sizeof(BCryptHash);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_HASH_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = GetHashLength();
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_HASH_BLOCK_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = GetHashBlockLength();
                    return STATUS_SUCCESS;
                }

                return BCryptAlgorithm::GetProperty(pszProperty, pbOutput, cbOutput, pcbResult, dwFlags); 
            }


            NTSTATUS
            WINAPI
            CreateHash(
                _Outptr_                                 BCryptHash** ppHash,
                _Out_writes_bytes_all_opt_(cbHashObject) PUCHAR   pbHashObject,
                _In_                                     ULONG   cbHashObject,
                _In_reads_bytes_opt_(cbSecret)           PUCHAR   pbSecret,   // optional
                _In_                                     ULONG   cbSecret,   // optional
                _In_                                     ULONG   dwFlags)
            {
                BCryptHash* _pBCryptHash = reinterpret_cast<BCryptHash*>(pbHashObject);
                if (_pBCryptHash)
                {
                    if (cbHashObject < sizeof(BCryptHash))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    new (_pBCryptHash) BCryptHash(this);
                    _pBCryptHash->bCanFree = false;
                }
                else
                {
                    if (cbHashObject != 0)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                    const auto _hProcessHeap = ((TEB*)NtCurrentTeb())->ProcessEnvironmentBlock->ProcessHeap;
                    _pBCryptHash = (BCryptHash*)HeapAlloc(_hProcessHeap, 0, sizeof(BCryptHash));
                    if (!_pBCryptHash)
                    {
                        return STATUS_NO_MEMORY;
                    }

                    new (_pBCryptHash) BCryptHash(this);
                }

                auto _Status = _pBCryptHash->Init(pbSecret, cbSecret, dwFlags);
                if (_Status)
                {
                    _pBCryptHash->Release();
                    return _Status;
                }
                *ppHash = _pBCryptHash;
                return STATUS_SUCCESS;
            }
        };

        struct BCryptRngAlgorithm : public BCryptAlgorithm
        {
            static NTSTATUS __fastcall Create(_In_ const BCryptMapItem* _pMapItem, _In_ ULONG _fOpenAlgorithmFlags, _Outptr_ BCryptAlgorithm** _ppAlgorithm)
            {
                *_ppAlgorithm = nullptr;

                const auto _hProcessHeap = ((TEB*)NtCurrentTeb())->ProcessEnvironmentBlock->ProcessHeap;
                auto _pBCryptAlgorithm = (BCryptRngAlgorithm*)HeapAlloc(_hProcessHeap, 0, sizeof(BCryptRngAlgorithm));
                if (!_pBCryptAlgorithm)
                {
                    return STATUS_NO_MEMORY;
                }

                new (_pBCryptAlgorithm) BCryptRngAlgorithm();
                _pBCryptAlgorithm->pMapItem = _pMapItem;
                _pBCryptAlgorithm->fOpenAlgorithmFlags = _fOpenAlgorithmFlags;
                *_ppAlgorithm = _pBCryptAlgorithm;
                return STATUS_SUCCESS;
            }
        };
        
        struct BCryptKey : public BCryptObject
        {
            static constexpr unsigned kMaxBlockLength = 16'384 / 8;

            BCryptAlgorithm* pAlgorithm = nullptr;
            HCRYPTKEY hKey = NULL;
            ULONG dwFlags = 0;

            BCryptKey(_In_ BCryptAlgorithm* _pAlgorithm)
                : BCryptObject(BCryptObjectType::Key)
                , pAlgorithm(_pAlgorithm)
            {
                pAlgorithm->AddRef();
            }

            ~BCryptKey()
            {
                if (hKey)
                    CryptDestroyKey(hKey);

                if (pAlgorithm)
                    pAlgorithm->Release();
            }

            virtual bool __fastcall IsKeyPair() const
            {
                return false;
            }

            NTSTATUS WINAPI Init(
                _In_reads_bytes_opt_(_cbSecret) PUCHAR _pbSecret,   // optional
                _In_                            ULONG  _cbSecret,   // optional
                _In_                            ULONG  _fFlags)
            {
                if (_pbSecret == nullptr || _fFlags)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                dwFlags = _fFlags;
                // https://learn.microsoft.com/zh-cn/windows/win32/seccrypto/example-c-program--importing-a-plaintext-key
                struct _PLAINTEXTKEYBLOB : public BLOBHEADER
                {
                    DWORD dwKeySize;
                    BYTE rgbKeyData[2048];
                };

                _PLAINTEXTKEYBLOB _KeyBlob;
                _KeyBlob.bType = PLAINTEXTKEYBLOB;
                _KeyBlob.bVersion = CUR_BLOB_VERSION;
                _KeyBlob.reserved = 0;
                if (pAlgorithm->pMapItem->uAlgId == CALG_AES)
                {
                    switch (_cbSecret)
                    {
                    case 128 / 8:
                        _KeyBlob.aiKeyAlg = CALG_AES_128;
                        break;
                    case 192 / 8:
                        _KeyBlob.aiKeyAlg = CALG_AES_192;
                        break;
                    case 256 / 8:
                        _KeyBlob.aiKeyAlg = CALG_AES_256;
                        break;
                    default:
                        return STATUS_INVALID_PARAMETER;
                    }
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_DES)
                {
                    // DES密钥长度只有64位
                    if (_cbSecret >= 64 / 8)
                    {
                        _cbSecret = 64 / 8;
                    }
                    else
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    _KeyBlob.aiKeyAlg = CALG_DES;
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_3DES)
                {
                    if (_cbSecret >= 192 / 8)
                    {
                        _cbSecret = 192 / 8;
                    }
                    else
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    _KeyBlob.aiKeyAlg = CALG_3DES;
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_3DES_112)
                {
                    if (_cbSecret >= 128 / 8)
                    {
                        _cbSecret = 128 / 8;
                    }
                    else
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    _KeyBlob.aiKeyAlg = CALG_3DES_112;
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_RC2)
                {
                    // RC2密钥长度最大128bit
                    if (_cbSecret < 1)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                    else if (_cbSecret > 16)
                    {
                        _cbSecret = 16;
                    }

                    _KeyBlob.aiKeyAlg = CALG_RC2;
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_RC4)
                {
                    if (_cbSecret < 1)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                    else if (_cbSecret > 16)
                    {
                        _cbSecret = 16;
                    }
                    _KeyBlob.aiKeyAlg = CALG_RC4;
                }
                else
                {
                    return STATUS_NOT_SUPPORTED;
                }
                _KeyBlob.dwKeySize = _cbSecret;
                memcpy(_KeyBlob.rgbKeyData, _pbSecret, _cbSecret);

                auto _bResult = CryptImportKey(pAlgorithm->hProv, reinterpret_cast<BYTE*>(&_KeyBlob), sizeof(BLOBHEADER) + sizeof(DWORD) + _cbSecret, NULL, CRYPT_EXPORTABLE, &hKey);
                // 避免密钥泄漏，所以立即将内存值清空！！！
                memset(&_KeyBlob, 0, sizeof(_KeyBlob));

                if (!_bResult)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (auto _uCryptMode = pAlgorithm->uCryptMode)
                {
                    if (!CryptSetKeyParam(hKey, KP_MODE, (const BYTE*)&_uCryptMode, 0))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                }

                if (auto _uEffectiveKeyBitCount = pAlgorithm->uEffectiveKeyBitCount)
                {
                    if (!CryptSetKeyParam(hKey, KP_EFFECTIVE_KEYLEN, (const BYTE*)&_uEffectiveKeyBitCount, 0))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }
                }

                return STATUS_SUCCESS;
            }


            DWORD __fastcall GetBlockLength() const
            {
                DWORD _cbBlockBitLength = 0;
                DWORD _cbData = sizeof(_cbBlockBitLength);
                if (!CryptGetKeyParam(hKey, KP_BLOCKLEN, (BYTE*)&_cbBlockBitLength, &_cbData, 0))
                {
                    return 0;
                }

                return max(_cbBlockBitLength / 8, 1);
            }
            
            NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_BLOCK_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    const auto _cbBlockLength = GetBlockLength();
                    if (!_cbBlockLength)
                    {
                        return STATUS_NOT_SUPPORTED;
                    }
                    *reinterpret_cast<DWORD*>(pbOutput) = _cbBlockLength;
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_ALGORITHM_NAME, pszProperty, -1) == 0)
                {
                    *pcbResult = pAlgorithm->pMapItem->cbAlgId;
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < pAlgorithm->pMapItem->cbAlgId)
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    memcpy(pbOutput, pAlgorithm->pMapItem->szAlgName, pAlgorithm->pMapItem->cbAlgId);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_PROVIDER_HANDLE, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(BCRYPT_ALG_HANDLE);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(BCRYPT_ALG_HANDLE))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<BCRYPT_ALG_HANDLE*>(pbOutput) = pAlgorithm;
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_CHAINING_MODE, pszProperty, -1) == 0)
                {
                    DWORD _uCryptMode = 0;
                    DWORD _cbResult = sizeof(_uCryptMode);
                    if (!CryptGetKeyParam(hKey, KP_MODE, (BYTE*)&_uCryptMode, &_cbResult, 0))
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    switch (_uCryptMode)
                    {
                    case CRYPT_MODE_CBC:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_CBC);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_CBC))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC));
                        return STATUS_SUCCESS;
                    case CRYPT_MODE_ECB:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_ECB);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_ECB))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB));
                        return STATUS_SUCCESS;
                    case CRYPT_MODE_CFB:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_CFB);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_CFB))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_CFB, sizeof(BCRYPT_CHAIN_MODE_CFB));
                        return STATUS_SUCCESS;
                    default:
                        return STATUS_NOT_SUPPORTED;
                    }
                }
                return STATUS_NOT_SUPPORTED;
            }
            
            NTSTATUS
            WINAPI
            SetProperty(
                _In_z_                  LPCWSTR _szProperty,
                _In_reads_bytes_(_cbInput)    PUCHAR   _pInput,
                _In_                    ULONG   _cbInput,
                _In_                    ULONG   _fFlags) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_CHAINING_MODE, _szProperty, -1) == 0)
                {
                    DWORD _uCryptMode;
                    if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CBC) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CBC, _countof(BCRYPT_CHAIN_MODE_CBC)) == 0)
                    {
                        _uCryptMode = CRYPT_MODE_CBC;
                    }
                    else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_ECB) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_ECB, _countof(BCRYPT_CHAIN_MODE_ECB)) == 0)
                    {
                        _uCryptMode = CRYPT_MODE_ECB;
                    }
                    else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CFB) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CFB, _countof(BCRYPT_CHAIN_MODE_CFB)) == 0)
                    {
                        _uCryptMode = CRYPT_MODE_CFB;
                    }
                    else
                    {
                        /*if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CCM) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CCM, _countof(BCRYPT_CHAIN_MODE_CCM)) == 0)
                        {
                            _uCryptMode = ;
                        }
                        else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_GCM) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_GCM, _countof(BCRYPT_CHAIN_MODE_GCM)) == 0)
                        {
                            _uCryptMode = ;
                        }*/
                        return STATUS_NOT_SUPPORTED;
                    }

                    if (!CryptSetKeyParam(hKey, KP_MODE, (const BYTE*)&_uCryptMode, 0))
                    {
                        return STATUS_NOT_SUPPORTED;
                    }
                    return STATUS_SUCCESS;
                }
                return STATUS_NOT_SUPPORTED;
            }
            
            virtual NTSTATUS WINAPI Encrypt(
                _In_reads_bytes_opt_(_cbInput)                    PUCHAR   _pInput,
                _In_                                        ULONG   _cbInput,
                _In_opt_                                    VOID* _pPaddingInfo,
                _Inout_updates_bytes_opt_(_cbIV)                    PUCHAR   _pIV,
                _In_                                        ULONG   _cbIV,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG* _pcbResult,
                _In_                                        ULONG   _fFlags)
            {
                BOOL _bFinal = FALSE;
                if (_fFlags & BCRYPT_BLOCK_PADDING)
                {
                    _bFinal = TRUE;
                }

                // 检测所需的缓冲区
                auto _cbOutputBufferNeed = _cbInput;
                if (!CryptEncrypt(hKey, NULL, _bFinal, 0, nullptr, &_cbOutputBufferNeed, 0))
                {
                    return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                }

                if (_pOutput)
                {
                    // 检测缓冲区是否充足
                    if (_cbOutput < _cbOutputBufferNeed)
                    {
                        *_pcbResult = _cbOutputBufferNeed;
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    if (!_pInput)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (_cbIV)
                    {
                        if (_pIV == nullptr)
                        {
                            return STATUS_INVALID_PARAMETER;
                        }

                        if (GetBlockLength() != _cbIV)
                        {
                            return STATUS_INVALID_PARAMETER;
                        }

                        if (!CryptSetKeyParam(hKey, KP_IV, _pIV, 0))
                        {
                            return STATUS_NOT_SUPPORTED;
                        }
                    }

                    if (_pOutput != _pInput)
                    {
                        memcpy(_pOutput, _pInput, _cbInput);
                    }

                    if (!CryptEncrypt(hKey, NULL, _bFinal, 0, _pOutput, &_cbInput, _cbOutput))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }
                    *_pcbResult = _cbInput;
                }
                else
                {
                    // 单纯计算返回块大小

                    *_pcbResult = _cbOutputBufferNeed;
                }                

                return STATUS_SUCCESS;
            }

            virtual NTSTATUS WINAPI Decrypt(
                _In_reads_bytes_opt_(_cbInput)              PUCHAR _pInput,
                _In_                                        ULONG _cbInput,
                _In_opt_                                    VOID* _pPaddingInfo,
                _Inout_updates_bytes_opt_(_cbIV)            PUCHAR _pIV,
                _In_                                        ULONG _cbIV,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR _pOutput,
                _In_                                        ULONG _cbOutput,
                _Out_                                       ULONG* _pcbResult,
                _In_                                        ULONG _fFlags)
            {              
                BOOL _bFinal = FALSE;
                if (_fFlags & BCRYPT_BLOCK_PADDING)
                {
                    _bFinal = TRUE;
                }

                // 检测所需的缓冲区
                auto _cbOutputBufferNeed = _cbInput;
                if (!CryptDecrypt(hKey, NULL, _bFinal, 0, nullptr, &_cbOutputBufferNeed))
                {
                    return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                }

                if (_pOutput)
                {
                    // 检测缓冲区
                    if (_cbOutput < _cbOutputBufferNeed)
                    {
                        *_pcbResult = _cbOutputBufferNeed;
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    if (!_pInput)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    const auto _uBlockLength = GetBlockLength();
                    if (_uBlockLength == 0)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (_cbIV)
                    {
                        if (_pIV == nullptr)
                        {
                            return STATUS_INVALID_PARAMETER;
                        }

                        if (_uBlockLength != _cbIV)
                        {
                            return STATUS_INVALID_PARAMETER;
                        }

                        if (!CryptSetKeyParam(hKey, KP_IV, _pIV, 0))
                        {
                            return STATUS_NOT_SUPPORTED;
                        }
                    }

                    if (_cbInput <= _cbOutput)
                    {
                        // 如果现有输出缓冲区足以容纳，那么我们直接干即可
                        if (_pInput != _pOutput)
                        {
                            memcpy(_pOutput, _pInput, _cbInput);
                        }
                        if (!CryptDecrypt(hKey, NULL, _bFinal, 0, _pOutput, &_cbInput))
                        {
                            return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                        }

                        *_pcbResult = _cbInput;
                        return STATUS_SUCCESS;
                    }
                    else
                    {
                        // 这时一定 _bFinal == TRUE
                        
                        // 现有输出缓冲区无法容纳，为了减少中间内存开销，我们分成2步进行
                        // 第一步，先把头部的数据先解密
                        DWORD _cbResult1 = 0;
                        if (_cbInput > _uBlockLength)
                        {
                            _cbResult1 = _cbInput - _uBlockLength;
                            memcpy(_pOutput, _pInput, _cbResult1);
                            _pInput += _cbResult1;
                            _cbInput = _uBlockLength;
                            if (!CryptDecrypt(hKey, NULL, FALSE, 0, _pOutput, &_cbResult1))
                            {
                                return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                            }

                            _pOutput += _cbResult1;
                        }

                        // 第二步：解密最后一块
                        BYTE _TmpOutputBuffer[kMaxBlockLength];
                        memcpy(_TmpOutputBuffer, _pInput, _cbInput);
                        if (!CryptDecrypt(hKey, NULL, _bFinal, 0, _TmpOutputBuffer, &_cbInput))
                        {
                            return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                        }

                        memcpy(_pOutput, _TmpOutputBuffer, _cbInput);
                        *_pcbResult = _cbResult1 + _cbInput;
                        return STATUS_SUCCESS;
                    }
                }
                else
                {
                    // 返回长度
                    *_pcbResult = _cbOutputBufferNeed;
                    return STATUS_SUCCESS;
                }
            }

            virtual NTSTATUS WINAPI ExportKey(
                _In_opt_                                    BCryptKey*   _pExportKey,
                _In_z_                                      LPCWSTR _szBlobType,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG*  _pcbResult,
                _In_                                        ULONG   _fFlags
                )
            {
                if (_pExportKey || _fFlags)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (StringCompareIgnoreCaseByAscii(_szBlobType, BCRYPT_KEY_DATA_BLOB, -1) == 0 || StringCompareIgnoreCaseByAscii(_szBlobType, BCRYPT_OPAQUE_KEY_BLOB, -1) == 0)
                {
                    struct _PLAINTEXTKEYBLOB : public BLOBHEADER
                    {
                        DWORD dwKeySize;
                        BYTE rgbKeyData[0];
                    };

                    // 内部布局恰好类似，做一些特殊优化
                    static_assert(sizeof(_BCRYPT_KEY_DATA_BLOB_HEADER) == sizeof(_PLAINTEXTKEYBLOB), "");

                    if (!CryptExportKey(hKey, NULL, PLAINTEXTKEYBLOB, 0, (BYTE*)_pOutput, &_cbOutput))
                    {
                        auto _lStatus = GetLastError();
                        if (_lStatus == ERROR_MORE_DATA)
                        {
                            *_pcbResult = _cbOutput;
                        }
                        return BCryptAlgorithm::CryptoErrorToNTStatus(_lStatus);
                    }

                    if (_pOutput)
                    {
                        auto _pBCryptKeyDataBlobHerder = reinterpret_cast<_BCRYPT_KEY_DATA_BLOB_HEADER*>(_pOutput);
                        _pBCryptKeyDataBlobHerder->dwMagic = BCRYPT_KEY_DATA_BLOB_MAGIC;
                        _pBCryptKeyDataBlobHerder->dwVersion = BCRYPT_KEY_DATA_BLOB_VERSION1;
                    }

                    *_pcbResult = _cbOutput;

                    return STATUS_SUCCESS;
                }
                else
                {
                    return STATUS_NOT_SUPPORTED;
                }
            }
        };

        template<typename BCryptAlgorithmType, typename BCryptKeyType, DWORD kDefaultCryptMode, DWORD kDefaultBlockSize>
        struct BCryptKeyAlgorithm : public BCryptAlgorithmByCryptoAPI<BCryptAlgorithmType>
        {
            using BCryptAlgorithmByCryptoAPI<BCryptAlgorithmType>::uCryptMode;
            using BCryptAlgorithmByCryptoAPI<BCryptAlgorithmType>::uEffectiveKeyBitCount;

            BCryptKeyAlgorithm()
            {
                uCryptMode = kDefaultCryptMode;
            }

            NTSTATUS WINAPI GetProperty(
                _In_z_                                      LPCWSTR pszProperty,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                ) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_OBJECT_LENGTH, pszProperty, -1) == 0)
                {
                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = sizeof(BCryptKeyType);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_CHAINING_MODE, pszProperty, -1) == 0)
                {
                    if (uCryptMode == 0)
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    switch (uCryptMode)
                    {
                    case CRYPT_MODE_CBC:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_CBC);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_CBC))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC));
                        return STATUS_SUCCESS;
                    case CRYPT_MODE_ECB:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_ECB);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_ECB))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB));
                        return STATUS_SUCCESS;
                    case CRYPT_MODE_CFB:
                        *pcbResult = sizeof(BCRYPT_CHAIN_MODE_CFB);
                        if (!pbOutput)
                        {
                            return STATUS_SUCCESS;
                        }
                        if (cbOutput < sizeof(BCRYPT_CHAIN_MODE_CFB))
                        {
                            return STATUS_BUFFER_TOO_SMALL;
                        }
                        memcpy(pbOutput, BCRYPT_CHAIN_MODE_CFB, sizeof(BCRYPT_CHAIN_MODE_CFB));
                        return STATUS_SUCCESS;
                    default:
                        return STATUS_NOT_SUPPORTED;
                    }
                }
                else if(StringCompareIgnoreCaseByAscii(BCRYPT_BLOCK_SIZE_LIST, pszProperty, -1) == 0)
                {
                    // 我也觉得有点奇怪，为什么AES这样的没有返回一个列表，仅仅返回一个值。
                    // 但是实际上微软的BCrypt也是如此。
                    if (kDefaultBlockSize == 0)
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = kDefaultBlockSize;
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_EFFECTIVE_KEY_LENGTH, pszProperty, -1) == 0)
                {
                    if (uEffectiveKeyBitCount == 0)
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    *pcbResult = sizeof(DWORD);
                    if (!pbOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < sizeof(DWORD))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    *reinterpret_cast<DWORD*>(pbOutput) = uEffectiveKeyBitCount;
                    return STATUS_SUCCESS;
                }
                return BCryptAlgorithmByCryptoAPI<BCryptAlgorithmType>::GetProperty(pszProperty, pbOutput, cbOutput, pcbResult, dwFlags);
            }

            NTSTATUS
            WINAPI
            SetProperty(
                _In_z_                  LPCWSTR _szProperty,
                _In_reads_bytes_(_cbInput)    PUCHAR   _pInput,
                _In_                    ULONG   _cbInput,
                _In_                    ULONG   _fFlags) override
            {
                if (StringCompareIgnoreCaseByAscii(BCRYPT_CHAINING_MODE, _szProperty, -1) == 0)
                {
                    if (uCryptMode == 0)
                    {
                        return STATUS_NOT_SUPPORTED;
                    }
                    else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CBC) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CBC, _countof(BCRYPT_CHAIN_MODE_CBC)) == 0)
                    {
                        uCryptMode = CRYPT_MODE_CBC;
                    }
                    else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_ECB) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_ECB, _countof(BCRYPT_CHAIN_MODE_ECB)) == 0)
                    {
                        uCryptMode = CRYPT_MODE_ECB;
                    }
                    else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CFB) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CFB, _countof(BCRYPT_CHAIN_MODE_CFB)) == 0)
                    {
                        uCryptMode = CRYPT_MODE_CFB;
                    }
                    else
                    {
                        /*if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_CCM) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_CCM, _countof(BCRYPT_CHAIN_MODE_CCM)) == 0)
                        {
                            uCryptMode = ;
                        }
                        else if (_cbInput == sizeof(BCRYPT_CHAIN_MODE_GCM) && StringCompareIgnoreCaseByAscii((const wchar_t*)_pInput, BCRYPT_CHAIN_MODE_GCM, _countof(BCRYPT_CHAIN_MODE_GCM)) == 0)
                        {
                            uCryptMode = ;
                        }*/
                        return STATUS_NOT_SUPPORTED;
                    }
                    
                    return STATUS_SUCCESS;
                }

                return BCryptAlgorithmByCryptoAPI<BCryptAlgorithmType>::SetProperty(_szProperty, _pInput, _cbInput, _fFlags);
            }

            NTSTATUS WINAPI GenerateSymmetricKey(
                _Out_                               BCryptKey**_ppKey,
                _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pbKeyObject,
                _In_                                ULONG   _cbKeyObject,
                _In_reads_bytes_(_cbSecret)               PUCHAR   _pbSecret,
                _In_                                ULONG   _cbSecret,
                _In_                                ULONG   _fFlags) override
            {
                *_ppKey = nullptr;
                BCryptKeyType* _pKey = nullptr;
                if (_cbKeyObject == 0)
                {
                    _pKey = (BCryptKeyType*)internal::Alloc(sizeof(BCryptKeyType));
                    new(_pKey) BCryptKeyType(this);
                }
                else
                {
                    if (_pbKeyObject == nullptr)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (_cbKeyObject < sizeof(BCryptKeyType))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    _pKey = reinterpret_cast<BCryptKeyType*>(_pbKeyObject);
                    new(_pKey) BCryptKeyType(this);
                    _pKey->bCanFree = false;
                }

                long _Status = _pKey->Init(_pbSecret, _cbSecret, _fFlags);
                if (_Status < 0)
                {
                    _pKey->Release();
                    return _Status;
                }
                *_ppKey = _pKey;
                return STATUS_SUCCESS;
            }


            NTSTATUS WINAPI ImportKey(
                _In_opt_                            BCryptKey* _pImportKey,
                _In_z_                              LPCWSTR _szBlobType,
                _Out_                               BCryptKey** _ppKey,
                _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pKeyObject,
                _In_                                ULONG   _cbKeyObject,
                _In_reads_bytes_(_cbInput)                PUCHAR   _pInput,
                _In_                                ULONG   _cbInput,
                _In_                                ULONG   _fFlags
                ) override
            {
                if (_pImportKey || _fFlags)
                {
                    return STATUS_INVALID_PARAMETER;
                }
                
                if (StringCompareIgnoreCaseByAscii(_szBlobType, BCRYPT_KEY_DATA_BLOB, -1) == 0 || StringCompareIgnoreCaseByAscii(_szBlobType, BCRYPT_OPAQUE_KEY_BLOB, -1) == 0)
                {
                    auto _pHerder = (_BCRYPT_KEY_DATA_BLOB_HEADER*)_pInput;
                    if (_pHerder == nullptr || _pHerder->dwMagic != BCRYPT_KEY_DATA_BLOB_MAGIC || _pHerder->dwVersion != BCRYPT_KEY_DATA_BLOB_VERSION1)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    // _pInput 读取缓冲区溢出
                    if (_pHerder->cbKeyData + sizeof(_BCRYPT_KEY_DATA_BLOB_HEADER) > _cbInput)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    return GenerateSymmetricKey(_ppKey, _pKeyObject, _cbKeyObject, (PUCHAR)&_pHerder[1], _pHerder->cbKeyData, 0);
                }

                return STATUS_NOT_SUPPORTED;
            }
        };

        struct BCryptAESAlgorithm : public BCryptKeyAlgorithm<BCryptAESAlgorithm, BCryptKey, CRYPT_MODE_CBC, 16>
        {
        };

        struct BCryptDESAlgorithm : public BCryptKeyAlgorithm<BCryptDESAlgorithm, BCryptKey, CRYPT_MODE_CBC, 8>
        {
        };

        struct BCrypt3DESAlgorithm : public BCryptKeyAlgorithm<BCrypt3DESAlgorithm, BCryptKey, CRYPT_MODE_CBC, 8>
        {
        };

        struct BCrypt3DES_112Algorithm : public BCryptKeyAlgorithm<BCrypt3DES_112Algorithm, BCryptKey, CRYPT_MODE_CBC, 8>
        {
        };

        struct BCryptRC2Algorithm : public BCryptKeyAlgorithm<BCryptRC2Algorithm, BCryptKey, CRYPT_MODE_CBC, 8>
        {
            BCryptRC2Algorithm()
            {
                // 微软BCrypt的RC2默认为128bits
                uEffectiveKeyBitCount = 128;
            }
        };
        
        struct BCryptRC4Algorithm : public BCryptKeyAlgorithm<BCryptRC4Algorithm, BCryptKey, 0, 1>
        {
        };

        /// <summary>
        /// RSA 密钥材料视图。指针指向调用方提供的导出缓冲区内部，字节序已转换为大端。
        /// </summary>
        struct RsaKeyMaterial
        {
            /// <summary>模数，大端序，长度 cbModulus。</summary>
            const BYTE* pModulus;
            /// <summary>指数（公钥指数 e 或私有指数 d），大端序，长度 cbExponent。</summary>
            const BYTE* pExponent;
            /// <summary>模数字节数。</summary>
            ULONG cbModulus;
            /// <summary>指数字节数。</summary>
            ULONG cbExponent;
        };

        // CNG 认可的 RSA 填充标志位：NONE（无填充）、PKCS1（v1.5）、OAEP。
        // PSS 属签名专用，其余位未定义，实测原生 CNG 一律返回 STATUS_INVALID_PARAMETER。
        static constexpr ULONG kRsaKnownPadFlags = BCRYPT_PAD_NONE | BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP;

        /// <summary>
        /// 计算指定模长对应的 CryptoAPI PRIVATEKEYBLOB 字节数。
        /// </summary>
        /// <param name="_cbModulus">模数字节数，必须是偶数且为 4 的倍数。</param>
        /// <returns>PRIVATEKEYBLOB 所需总字节数（含 20 字节头）。</returns>
        static ULONG __fastcall GetRsaPrivateBlobSize(_In_ ULONG _cbModulus) noexcept
        {
            // PRIVATEKEYBLOB 除 20 字节头（PUBLICKEYSTRUC + RSAPUBKEY）外，还包含：
            //   modulus、privateExponent       各 cbModulus 字节
            //   prime1、prime2、exponent1、exponent2、coefficient 各 cbModulus / 2 字节
            // 合计 = 2 * cbModulus + 5 * (cbModulus / 2) = cbModulus * 9 / 2
            return sizeof(_PRIVATEKEYBLOB) + _cbModulus * 9 / 2;
        }

        /// <summary>
        /// 从 CryptoAPI 密钥句柄读取 RSA 位长。
        /// PAD_NONE 与尺寸探测都以位长作为模长，导入路径必须补齐，否则会按 0 长度处理。
        /// </summary>
        /// <param name="_hKey">CryptoAPI 的 RSA 密钥句柄。</param>
        /// <param name="_puBitLength">成功时接收位长（如 1024）；失败时内容不变。</param>
        /// <returns>true：读取成功；false：句柄无效或 CryptoAPI 未给出 KP_KEYLEN，调用方应视为导入失败。</returns>
        static bool __fastcall TryGetRsaKeyBitLength(_In_ HCRYPTKEY _hKey, _Out_ ULONG* _puBitLength) noexcept
        {
            if (_hKey == NULL || _puBitLength == nullptr)
            {
                return false;
            }

            ULONG _uKeyBits = 0;
            DWORD _cbKeyBits = static_cast<DWORD>(sizeof(_uKeyBits));
            if (!CryptGetKeyParam(_hKey, KP_KEYLEN, reinterpret_cast<PBYTE>(&_uKeyBits), &_cbKeyBits, 0))
            {
                return false;
            }

            *_puBitLength = _uKeyBits;
            return true;
        }

        /// <summary>
        /// 从 CryptoAPI 密钥句柄导出公钥材料（模数与公钥指数），并将模数原地转换为大端序。
        /// 公钥句柄与私钥句柄都可用于导出各自的公钥部分。
        /// </summary>
        /// <param name="_hKey">CryptoAPI 的 RSA 密钥句柄，必须支持 PUBLICKEYBLOB 导出。</param>
        /// <param name="_pBlobBuffer">
        ///   供 CryptExportKey 写入 PUBLICKEYBLOB 的缓冲区，长度至少为
        ///   sizeof(_PUBLICKEYBLOB) + 模长（16384 位密钥为 2068 字节）。
        /// </param>
        /// <param name="_cbBlobBuffer">_pBlobBuffer 的字节数。</param>
        /// <param name="_pExponentBuffer">接收大端公钥指数的缓冲区，长度至少 sizeof(DWORD)（pubexp 最大 4 字节）。</param>
        /// <param name="_pMaterial">成功时回填模数与指数视图，指针指向上述两个缓冲区。</param>
        /// <returns>
        ///   STATUS_SUCCESS：导出成功。
        ///   STATUS_INVALID_PARAMETER：指针为空，或 blob 的 magic/bitlen 非法。
        ///   STATUS_BUFFER_TOO_SMALL：_cbBlobBuffer 不足。
        ///   其他错误码：CryptExportKey 失败的映射结果（如密钥不可导出）。
        /// </returns>
        /// <remarks>
        ///   本函数只读句柄，不修改 CryptoAPI 密钥状态，可在任意线程并发调用。
        ///   返回的指针仅在对应缓冲区有效期内有效，不另行分配内存。
        /// </remarks>
        static NTSTATUS __fastcall ExportRsaPublicKeyMaterial(
            _In_ HCRYPTKEY _hKey,
            _Out_writes_bytes_(_cbBlobBuffer) BYTE* _pBlobBuffer,
            _In_ ULONG _cbBlobBuffer,
            _Out_writes_bytes_(sizeof(DWORD)) BYTE* _pExponentBuffer,
            _Out_ RsaKeyMaterial* _pMaterial) noexcept
        {
            if (_hKey == NULL || _pBlobBuffer == nullptr || _pExponentBuffer == nullptr || _pMaterial == nullptr)
            {
                return STATUS_INVALID_PARAMETER;
            }

            DWORD _cbBlob = 0;
            if (!CryptExportKey(_hKey, NULL, PUBLICKEYBLOB, 0, nullptr, &_cbBlob))
            {
                return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
            }

            if (_cbBlob > _cbBlobBuffer)
            {
                return STATUS_BUFFER_TOO_SMALL;
            }

            if (!CryptExportKey(_hKey, NULL, PUBLICKEYBLOB, 0, _pBlobBuffer, &_cbBlob))
            {
                return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
            }

            if (_cbBlob < sizeof(_PUBLICKEYBLOB))
            {
                return STATUS_INVALID_PARAMETER;
            }

            auto _pBlob = reinterpret_cast<_PUBLICKEYBLOB*>(_pBlobBuffer);
            // 0x31415352 即 "RSA1"，CryptoAPI 的公钥 BLOB magic
            if (_pBlob->magic != 0x31415352 || _pBlob->bitlen == 0 || (_pBlob->bitlen & 63) != 0)
            {
                return STATUS_INVALID_PARAMETER;
            }

            const ULONG _cbModulus = _pBlob->bitlen / 8;
            if (_cbBlob < sizeof(_PUBLICKEYBLOB) + _cbModulus)
            {
                return STATUS_INVALID_PARAMETER;
            }

            // CryptoAPI 的 modulus 为小端序，RsaModPow 需要大端序，原地反转即可
            auto _pModulus = _pBlobBuffer + sizeof(_PUBLICKEYBLOB);
            MoveAndReverse(_pModulus, _pModulus, _cbModulus);

            const ULONG _cbExponent = GetBCryptPublicExpLength(_pBlob->pubexp);
            for (ULONG _i = 0; _i != _cbExponent; ++_i)
            {
                _pExponentBuffer[_i] = (BYTE)(_pBlob->pubexp >> (8 * (_cbExponent - 1 - _i)));
            }

            _pMaterial->pModulus = _pModulus;
            _pMaterial->cbModulus = _cbModulus;
            _pMaterial->pExponent = _pExponentBuffer;
            _pMaterial->cbExponent = _cbExponent;
            return STATUS_SUCCESS;
        }

        /// <summary>
        /// 从 CryptoAPI 密钥句柄导出私钥材料（模数与私有指数 d），并原地转换为大端序。
        /// 只有包含私有部分的句柄才能导出成功；仅公钥句柄会返回 STATUS_INVALID_PARAMETER。
        /// </summary>
        /// <param name="_hKey">CryptoAPI 的 RSA 密钥句柄。</param>
        /// <param name="_pBlobBuffer">
        ///   供 CryptExportKey 写入 PRIVATEKEYBLOB 的缓冲区，长度至少为 GetRsaPrivateBlobSize(模长)
        ///   （16384 位密钥为 9236 字节）。
        /// </param>
        /// <param name="_cbBlobBuffer">_pBlobBuffer 的字节数。</param>
        /// <param name="_pMaterial">成功时回填模数与私有指数视图，指针指向 _pBlobBuffer 内部。</param>
        /// <returns>
        ///   STATUS_SUCCESS：导出成功。
        ///   STATUS_INVALID_PARAMETER：指针为空、句柄不含私有部分，或 blob 的 magic/bitlen 非法。
        ///   STATUS_BUFFER_TOO_SMALL：_cbBlobBuffer 不足。
        ///   其他错误码：第二次 CryptExportKey 失败的映射结果。
        /// </returns>
        /// <remarks>
        ///   "不含私有部分"用第一次 CryptExportKey(PRIVATEKEYBLOB) 是否成功来判定，
        ///   这样公钥句柄与原生 CNG 一样无法用于私钥运算，且不泄漏内部实现细节。
        ///   缓冲区在返回前由调用方负责清零（含私有指数）。
        /// </remarks>
        static NTSTATUS __fastcall ExportRsaPrivateKeyMaterial(
            _In_ HCRYPTKEY _hKey,
            _Out_writes_bytes_(_cbBlobBuffer) BYTE* _pBlobBuffer,
            _In_ ULONG _cbBlobBuffer,
            _Out_ RsaKeyMaterial* _pMaterial) noexcept
        {
            if (_hKey == NULL || _pBlobBuffer == nullptr || _pMaterial == nullptr)
            {
                return STATUS_INVALID_PARAMETER;
            }

            DWORD _cbBlob = 0;
            if (!CryptExportKey(_hKey, NULL, PRIVATEKEYBLOB, 0, nullptr, &_cbBlob))
            {
                // 只有公钥部分时这里就会失败，调用方据此判定“不支持公钥解密”
                return STATUS_INVALID_PARAMETER;
            }

            if (_cbBlob > _cbBlobBuffer)
            {
                return STATUS_BUFFER_TOO_SMALL;
            }

            if (!CryptExportKey(_hKey, NULL, PRIVATEKEYBLOB, 0, _pBlobBuffer, &_cbBlob))
            {
                return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
            }

            if (_cbBlob < sizeof(_PRIVATEKEYBLOB))
            {
                return STATUS_INVALID_PARAMETER;
            }

            auto _pBlob = reinterpret_cast<_PRIVATEKEYBLOB*>(_pBlobBuffer);
            // 0x32415352 即 "RSA2"，CryptoAPI 的私钥 BLOB magic
            if (_pBlob->magic != 0x32415352 || _pBlob->bitlen == 0 || (_pBlob->bitlen & 63) != 0)
            {
                return STATUS_INVALID_PARAMETER;
            }

            const ULONG _cbModulus = _pBlob->bitlen / 8;
            if (_cbBlob < GetRsaPrivateBlobSize(_cbModulus))
            {
                return STATUS_INVALID_PARAMETER;
            }

            // CryptoAPI 的 modulus、privateExponent 均为小端序，原地反转为大端序
            auto _pModulus = _pBlobBuffer + sizeof(_PRIVATEKEYBLOB);
            MoveAndReverse(_pModulus, _pModulus, _cbModulus);

            // privateExponent 是 PRIVATEKEYBLOB 的最后一个字段
            auto _pPrivateExponent = _pBlobBuffer + sizeof(_PRIVATEKEYBLOB) + _cbModulus + _cbModulus / 2 * 5;
            MoveAndReverse(_pPrivateExponent, _pPrivateExponent, _cbModulus);

            _pMaterial->pModulus = _pModulus;
            _pMaterial->cbModulus = _cbModulus;
            _pMaterial->pExponent = _pPrivateExponent;
            _pMaterial->cbExponent = _cbModulus;
            return STATUS_SUCCESS;
        }

        struct BCryptKeyPair : public BCryptKey
        {
            ULONG uBitLength = 0;

            BCryptKeyPair(_In_ BCryptAlgorithm* _pAlgorithm)
                : BCryptKey(_pAlgorithm)
            {
            }
            
            bool __fastcall IsKeyPair() const override
            {
                return true;
            }

            NTSTATUS WINAPI New(
                _In_    ULONG _uBitLength,
                _In_    ULONG _fFlags)
            {
                dwFlags = _fFlags;
                ALG_ID _AlgId;
                DWORD _fGenKeyFlags = CRYPT_EXPORTABLE;

                if (pAlgorithm->pMapItem->uAlgId == CALG_RSA_KEYX)
                {
                    _AlgId = AT_KEYEXCHANGE;

                    // https://learn.microsoft.com/zh-cn/windows/win32/api/bcrypt/nf-bcrypt-bcryptgeneratekeypair
                    // 微软文档说明，只能是 512 ~ 16'384位 并且是64的倍数
                    if (_uBitLength < 512 || _uBitLength > 16'384 || (_uBitLength & (64 -1)))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    _fGenKeyFlags |= (_uBitLength << 16);
                }
                else if (pAlgorithm->pMapItem->uAlgId == CALG_RSA_SIGN)
                {
                    _AlgId = AT_SIGNATURE;

                    // https://learn.microsoft.com/zh-cn/windows/win32/api/bcrypt/nf-bcrypt-bcryptgeneratekeypair
                    // 微软文档说明，只能是 512 ~ 16'384位 并且是64的倍数
                    if (_uBitLength < 512 || _uBitLength > 16'384 || (_uBitLength & (64 - 1)))
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    _fGenKeyFlags |= (_uBitLength << 16);
                }
                else
                {
                    return STATUS_NOT_SUPPORTED;
                }
                
                auto _bResult = CryptGenKey(pAlgorithm->hProv, _AlgId, _fGenKeyFlags, &hKey);

                if (!_bResult)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                uBitLength = _uBitLength;
                return STATUS_SUCCESS;
            }

            /// <summary>
            /// RSA BCRYPT_PAD_NONE 加密：对输入做裸模幂 c = m^e mod n。
            /// 校验顺序与 *pcbResult 的写入行为对齐原生 CNG（见 Specs §3.2.1）。
            /// </summary>
            /// <param name="_pInput">待加密的大端明文块；cbInput 大于模长时只使用前「模长」字节（对齐 CNG）。</param>
            /// <param name="_cbInput">输入字节数。</param>
            /// <param name="_pOutput">输出缓冲区；为 nullptr 时只回填所需大小。</param>
            /// <param name="_cbOutput">输出缓冲区字节数。</param>
            /// <param name="_pcbResult">返回实际（或所需）输出字节数；为 nullptr 时返回 STATUS_INVALID_PARAMETER。</param>
            /// <returns>
            ///   STATUS_SUCCESS：成功（pOutput 为 nullptr 时为尺寸探测成功）。
            ///   STATUS_INVALID_PARAMETER：_pcbResult/_pInput 为空、_cbInput 小于模长，或输入值不小于模数。
            ///   STATUS_BUFFER_TOO_SMALL：_cbOutput 小于模长。
            ///   STATUS_NO_MEMORY：临时缓冲区分配失败。
            ///   其他错误码：公钥材料导出失败（如密钥不可导出）。
            /// </returns>
            /// <remarks>
            ///   原生 CNG 在校验输入前就把 *pcbResult 写为模长，此处保持一致；
            ///   pPaddingInfo、pIV、cbIV 在无填充模式下被忽略。可在任意线程并发调用。
            /// </remarks>
            NTSTATUS WINAPI EncryptPadNone(
                _In_reads_bytes_opt_(_cbInput)                    PUCHAR   _pInput,
                _In_                                        ULONG   _cbInput,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG* _pcbResult) noexcept
            {
                if (_pcbResult == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                const ULONG _cbModulus = uBitLength / 8;

                // CNG 在校验任何输入参数之前就已写入模长
                *_pcbResult = _cbModulus;
                if (_pOutput == nullptr)
                {
                    return STATUS_SUCCESS;
                }

                // 实测 CNG：输出缓冲区不足的判定早于输入指针/长度/数值校验
                if (_cbOutput < _cbModulus)
                {
                    return STATUS_BUFFER_TOO_SMALL;
                }

                if (_pInput == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                // CNG 允许 cbInput 大于模长，此时只取前「模长」字节，多余尾字节被忽略
                if (_cbInput < _cbModulus)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                const ULONG _cbBlobBuffer = sizeof(_PUBLICKEYBLOB) + _cbModulus;
                auto _pBlobBuffer = reinterpret_cast<PBYTE>(_malloca(_cbBlobBuffer));
                if (_pBlobBuffer == nullptr)
                {
                    return STATUS_NO_MEMORY;
                }

                BYTE _PublicExpBuffer[sizeof(DWORD)];
                RsaKeyMaterial _Material;
                auto _Status = ExportRsaPublicKeyMaterial(hKey, _pBlobBuffer, _cbBlobBuffer, _PublicExpBuffer, &_Material);
                if (_Status >= 0)
                {
                    // 原生 CNG 要求裸模幂的底数小于模数，否则返回 STATUS_INVALID_PARAMETER
                    if (RsaCompareBe(_pInput, _Material.pModulus, _cbModulus) >= 0)
                    {
                        _Status = STATUS_INVALID_PARAMETER;
                    }
                    else
                    {
                        _Status = RsaModPow(_Material.pModulus, _Material.cbModulus, _Material.pExponent, _Material.cbExponent, _pInput, _pOutput);
                    }
                }
                else if (_Status == STATUS_BUFFER_TOO_SMALL)
                {
                    // 缓冲区由本函数按 uBitLength 精确分配，不应发生；出现即视为密钥对象不一致
                    _Status = STATUS_INVALID_PARAMETER;
                }

                SecureZeroMemory(_pBlobBuffer, _cbBlobBuffer);
                _freea(_pBlobBuffer);
                return _Status;
            }

            /// <summary>
            /// RSA BCRYPT_PAD_NONE 解密：对输入做裸模幂 m = c^d mod n。
            /// 只有包含私有部分的密钥句柄可用；公钥句柄返回 STATUS_INVALID_PARAMETER（对齐原生 CNG）。
            /// </summary>
            /// <param name="_pInput">待解密的定长大端密文块；cbInput 大于模长时只使用前「模长」字节。</param>
            /// <param name="_cbInput">输入字节数。</param>
            /// <param name="_pOutput">输出缓冲区；为 nullptr 时只回填所需大小。</param>
            /// <param name="_cbOutput">输出缓冲区字节数；不足时返回 STATUS_INVALID_PARAMETER（对齐原生 CNG，而非 BUFFER_TOO_SMALL）。</param>
            /// <param name="_pcbResult">返回实际（或所需）输出字节数；为 nullptr 时返回 STATUS_INVALID_PARAMETER。</param>
            /// <returns>
            ///   STATUS_SUCCESS：成功（pOutput 为 nullptr 时为尺寸探测成功）。
            ///   STATUS_INVALID_PARAMETER：_pcbResult/_pInput 为空、_cbInput 小于模长、输入值不小于模数、
            ///     句柄不含私有部分，或 _cbOutput 小于模长。
            ///   STATUS_NO_MEMORY：临时缓冲区分配失败。
            /// </returns>
            /// <remarks>
            ///   原生 CNG 在输入校验失败时把 *pcbResult 写为 0，通过输入校验后写为模长，此处保持一致。
            ///   私有指数使用前会先导出到临时缓冲区，返回前通过 SecureZeroMemory 清理。
            /// </remarks>
            NTSTATUS WINAPI DecryptPadNone(
                _In_reads_bytes_opt_(_cbInput)                    PUCHAR   _pInput,
                _In_                                        ULONG   _cbInput,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG* _pcbResult) noexcept
            {
                if (_pcbResult == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                const ULONG _cbModulus = uBitLength / 8;

                // CNG 先清零，输入校验通过后才写入模长
                *_pcbResult = 0;
                if (_pInput == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (_cbInput < _cbModulus)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (_pOutput == nullptr)
                {
                    *_pcbResult = _cbModulus;
                    return STATUS_SUCCESS;
                }

                *_pcbResult = _cbModulus;

                const ULONG _cbBlobBuffer = GetRsaPrivateBlobSize(_cbModulus);
                auto _pBlobBuffer = reinterpret_cast<PBYTE>(_malloca(_cbBlobBuffer));
                if (_pBlobBuffer == nullptr)
                {
                    return STATUS_NO_MEMORY;
                }

                RsaKeyMaterial _Material;
                auto _Status = ExportRsaPrivateKeyMaterial(hKey, _pBlobBuffer, _cbBlobBuffer, &_Material);
                if (_Status >= 0)
                {
                    if (RsaCompareBe(_pInput, _Material.pModulus, _cbModulus) >= 0)
                    {
                        _Status = STATUS_INVALID_PARAMETER;
                    }
                    else if (_cbOutput < _cbModulus)
                    {
                        // 实测 CNG 对解密输出缓冲区不足返回 INVALID_PARAMETER，而不是 BUFFER_TOO_SMALL
                        _Status = STATUS_INVALID_PARAMETER;
                    }
                    else
                    {
                        _Status = RsaModPow(_Material.pModulus, _Material.cbModulus, _Material.pExponent, _Material.cbExponent, _pInput, _pOutput);
                    }
                }
                else if (_Status == STATUS_BUFFER_TOO_SMALL)
                {
                    // 缓冲区由本函数按 uBitLength 精确分配，不应发生；出现即视为密钥对象不一致
                    _Status = STATUS_INVALID_PARAMETER;
                }

                // 私钥指数就在该缓冲区里，必须清零后再释放
                SecureZeroMemory(_pBlobBuffer, _cbBlobBuffer);
                _freea(_pBlobBuffer);
                return _Status;
            }

            NTSTATUS WINAPI Encrypt(
                _In_reads_bytes_opt_(_cbInput)                    PUCHAR   _pInput,
                _In_                                        ULONG   _cbInput,
                _In_opt_                                    VOID* _pPaddingInfo,
                _Inout_updates_bytes_opt_(_cbIV)                    PUCHAR   _pIV,
                _In_                                        ULONG   _cbIV,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG* _pcbResult,
                _In_                                        ULONG   _fFlags) override
            {
                if (_pcbResult == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                // 实测 CNG：非法 Flags（PSS 属签名专用，其余位未定义）先写 *pcbResult = 0 再返回 INVALID_PARAMETER
                if ((_fFlags & ~(kRsaKnownPadFlags)) != 0)
                {
                    *_pcbResult = 0;
                    return STATUS_INVALID_PARAMETER;
                }

                // 实测 CNG：PKCS1 与 OAEP 同时置位属冲突，先写 *pcbResult = 模长 再返回 INVALID_PARAMETER
                if ((_fFlags & (BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP)) == (BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP))
                {
                    *_pcbResult = uBitLength / 8;
                    return STATUS_INVALID_PARAMETER;
                }

                // 实测 CNG：Flags == 0 与「包含 BCRYPT_PAD_NONE 位」的组合同样按裸模幂处理
                if (_fFlags == 0 || (_fFlags & BCRYPT_PAD_NONE) != 0)
                {
                    return EncryptPadNone(_pInput, _cbInput, _pOutput, _cbOutput, _pcbResult);
                }

                if ((_fFlags & BCRYPT_PAD_OAEP) != 0)
                {
                    // CryptoAPI 无法表达 OAEP；先按原生成功路径回填模长，再报告不支持
                    *_pcbResult = uBitLength / 8;
                    return STATUS_NOT_SUPPORTED;
                }

                auto _cbOutputBufferNeed = _cbInput;
                if (!CryptEncrypt(hKey, NULL, TRUE, 0, nullptr, &_cbOutputBufferNeed, 0))
                {
                    const auto _lStatus = GetLastError();
                    if (_pOutput == nullptr && NTE_BAD_LEN == _lStatus)
                    {
                        *_pcbResult = uBitLength / 8;
                        return STATUS_SUCCESS;
                    }

                    return BCryptAlgorithm::CryptoErrorToNTStatus(_lStatus);
                }

                if (_pOutput == nullptr)
                {
                    *_pcbResult = _cbOutputBufferNeed;
                    return STATUS_SUCCESS;
                }

                if (_pInput == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (_cbOutput < _cbOutputBufferNeed)
                {
                    *_pcbResult = _cbOutputBufferNeed;
                    return STATUS_BUFFER_TOO_SMALL;
                }

                if (_pOutput != _pInput)
                {
                    memcpy(_pOutput, _pInput, _cbInput);
                }

                if (!CryptEncrypt(hKey, NULL, TRUE, 0, _pOutput, &_cbInput, _cbOutput))
                {
                    return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                }

                *_pcbResult = _cbInput;
                return STATUS_SUCCESS;
            }

            NTSTATUS WINAPI Decrypt(
                _In_reads_bytes_opt_(_cbInput)              PUCHAR _pInput,
                _In_                                        ULONG _cbInput,
                _In_opt_                                    VOID* _pPaddingInfo,
                _Inout_updates_bytes_opt_(_cbIV)            PUCHAR _pIV,
                _In_                                        ULONG _cbIV,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR _pOutput,
                _In_                                        ULONG _cbOutput,
                _Out_                                       ULONG* _pcbResult,
                _In_                                        ULONG _fFlags) override
            {
                if (_pcbResult == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                // 与加密侧一致：非法 Flags 先写 *pcbResult = 0 再返回 INVALID_PARAMETER
                if ((_fFlags & ~(kRsaKnownPadFlags)) != 0)
                {
                    *_pcbResult = 0;
                    return STATUS_INVALID_PARAMETER;
                }

                // 与加密侧一致：PKCS1 与 OAEP 同时置位属冲突，先写 *pcbResult = 0 再返回 INVALID_PARAMETER
                if ((_fFlags & (BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP)) == (BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP))
                {
                    *_pcbResult = 0;
                    return STATUS_INVALID_PARAMETER;
                }

                if (_fFlags == 0 || (_fFlags & BCRYPT_PAD_NONE) != 0)
                {
                    return DecryptPadNone(_pInput, _cbInput, _pOutput, _cbOutput, _pcbResult);
                }

                if ((_fFlags & BCRYPT_PAD_OAEP) != 0)
                {
                    // 实测 CNG 在 OAEP 下先写 0；CryptoAPI 无法表达 OAEP，报告不支持
                    *_pcbResult = 0;
                    return STATUS_NOT_SUPPORTED;
                }

                if (_pInput == nullptr)
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (_pOutput == nullptr)
                {
                    *_pcbResult = _cbInput;
                    return STATUS_SUCCESS;
                }

                if (_cbOutput < _cbInput)
                {
                    *_pcbResult = _cbInput;
                    return STATUS_BUFFER_TOO_SMALL;
                }

                memcpy(_pOutput, _pInput, _cbInput);
                if (!CryptDecrypt(hKey, NULL, TRUE, 0, _pOutput, &_cbInput))
                {
                    const auto _uLastError = GetLastError();
                    return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                }

                *_pcbResult = _cbInput;
                return STATUS_SUCCESS;
            }

            NTSTATUS WINAPI ExportKey(
                _In_opt_                                    BCryptKey* _pExportKey,
                _In_z_                                      LPCWSTR _szBlobType,
                _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR _pOutput,
                _In_                                        ULONG   _cbOutput,
                _Out_                                       ULONG*  _pcbResult,
                _In_                                        ULONG   _fFlags
                ) override
            {
                const HCRYPTKEY _hExpKey = _pExportKey ? _pExportKey->hKey : NULL;

                if (StringCompareIgnoreCaseByAscii(BCRYPT_RSAFULLPRIVATE_BLOB, _szBlobType, -1) == 0)
                {
                    DWORD _cbResult = _cbOutput;
                    if (!CryptExportKey(hKey, _hExpKey, PRIVATEKEYBLOB, 0, (BYTE*)_pOutput, &_cbResult))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }

                    if (!_pOutput)
                    {
                        // _BCRYPT_RSAFULLPRIVATE_BLOB 比 _PRIVATEKEYBLOB最多多8个字节
                        *_pcbResult = _cbResult + 8;
                        return STATUS_SUCCESS;
                    }
                    *_pcbResult = _cbOutput;
                    // _BCRYPT_RSAPRIVATE_BLOB 大小必定小于 _PRIVATEKEYBLOB，所以转换必然成功。
                    if (!((_PRIVATEKEYBLOB*)_pOutput)->To<_BCRYPT_RSAFULLPRIVATE_BLOB>(_pcbResult))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_RSAPRIVATE_BLOB, _szBlobType, -1) == 0)
                {
                    if (!CryptExportKey(hKey, _hExpKey, PRIVATEKEYBLOB, 0, (BYTE*)_pOutput, &_cbOutput))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }

                    *_pcbResult = _cbOutput;
                    if (!_pOutput)
                    {
                        return STATUS_SUCCESS;
                    }

                    // _BCRYPT_RSAPRIVATE_BLOB 大小必定小于 _PRIVATEKEYBLOB，所以转换必然成功。
                    ((_PRIVATEKEYBLOB*)_pOutput)->To<_BCRYPT_RSAPRIVATE_BLOB>(_pcbResult);
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(BCRYPT_RSAPUBLIC_BLOB, _szBlobType, -1) == 0
                    || StringCompareIgnoreCaseByAscii(BCRYPT_PUBLIC_KEY_BLOB, _szBlobType, -1) == 0)
                {
                    DWORD _cbResult = _cbOutput;
                    if (!CryptExportKey(hKey, _hExpKey, PUBLICKEYBLOB, 0, (BYTE*)_pOutput, &_cbResult))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }

                    if (!_pOutput)
                    {
                        //  比 _PUBLICKEYBLOB 最多大 8个字节
                        *_pcbResult = _cbResult + 8;
                        return STATUS_SUCCESS;
                    }
                    
                    *_pcbResult = _cbOutput;
                    if (!((_PUBLICKEYBLOB*)_pOutput)->To<_BCRYPT_RSAPUBLIC_BLOB>(_pcbResult))
                    {
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(LEGACY_RSAPRIVATE_BLOB, _szBlobType, -1) == 0
                    || StringCompareIgnoreCaseByAscii(BCRYPT_PRIVATE_KEY_BLOB, _szBlobType, -1) == 0)
                {
                    if (!CryptExportKey(hKey, _hExpKey, PRIVATEKEYBLOB, 0, (BYTE*)_pOutput, &_cbOutput))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }
                    *_pcbResult = _cbOutput;
                    return STATUS_SUCCESS;
                }
                else if (StringCompareIgnoreCaseByAscii(LEGACY_RSAPUBLIC_BLOB, _szBlobType, -1) == 0)
                {
                    if (!CryptExportKey(hKey, _hExpKey, PUBLICKEYBLOB, 0, (BYTE*)_pOutput, &_cbOutput))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }
                    *_pcbResult = _cbOutput;
                    return STATUS_SUCCESS;
                }
                else
                {
                    return STATUS_NOT_SUPPORTED;
                }
            }

            NTSTATUS
            WINAPI
            SignHash(
                _In_opt_                                    VOID* pPaddingInfo,
                _In_reads_bytes_(cbInput)                        PUCHAR   pbInput,
                _In_                                        ULONG   cbInput,
                _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
                _In_                                        ULONG   cbOutput,
                _Out_                                       ULONG* pcbResult,
                _In_                                        ULONG   dwFlags
                )
            {
                if (hKey == NULL)
                {
                    return STATUS_INVALID_HANDLE;
                }

                DWORD _fCryptoFlags = 0;
                ALG_ID _uHashAlgId = 0;
                ULONG _cbExpectedHash = 0;
                if (dwFlags == BCRYPT_PAD_PKCS1)
                {
                    auto _pPkcs1Info = reinterpret_cast<const BCRYPT_PKCS1_PADDING_INFO*>(pPaddingInfo);
                    if (_pPkcs1Info == nullptr || _pPkcs1Info->pszAlgId == nullptr)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (!TryGetHashAlgInfo(_pPkcs1Info->pszAlgId, &_uHashAlgId, &_cbExpectedHash))
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    if (cbInput != _cbExpectedHash)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    HCRYPTHASH _hHash = NULL;
                    if (!CryptCreateHash(pAlgorithm->hProv, _uHashAlgId, NULL, 0, &_hHash))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }

                    if (!CryptSetHashParam(_hHash, HP_HASHVAL, pbInput, 0))
                    {
                        const auto _uLastError = GetLastError();
                        CryptDestroyHash(_hHash);
                        return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                    }

                    DWORD _cbSignature = 0;
                    DWORD _uKeySpec = AT_KEYEXCHANGE;
                    if (pAlgorithm->pMapItem->uAlgId == CALG_RSA_SIGN)
                    {
                        _uKeySpec = AT_SIGNATURE;
                    }

                    if (!CryptSignHashW(_hHash, _uKeySpec, nullptr, _fCryptoFlags, nullptr, &_cbSignature))
                    {
                        const auto _uLastError = GetLastError();
                        CryptDestroyHash(_hHash);
                        return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                    }

                    if (pbOutput == nullptr)
                    {
                        CryptDestroyHash(_hHash);
                        *pcbResult = _cbSignature;
                        return STATUS_SUCCESS;
                    }

                    if (cbOutput < _cbSignature)
                    {
                        CryptDestroyHash(_hHash);
                        *pcbResult = _cbSignature;
                        return STATUS_BUFFER_TOO_SMALL;
                    }

                    if (!CryptSignHashW(_hHash, _uKeySpec, nullptr, _fCryptoFlags, pbOutput, &_cbSignature))
                    {
                        const auto _uLastError = GetLastError();
                        CryptDestroyHash(_hHash);
                        return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                    }

                    CryptDestroyHash(_hHash);

                    MoveAndReverse(pbOutput, pbOutput, _cbSignature);
                    *pcbResult = _cbSignature;
                    return STATUS_SUCCESS;
                }
                else if (dwFlags == BCRYPT_PAD_PSS)
                {
                    return STATUS_NOT_SUPPORTED;
                }
                else
                {
                    return STATUS_INVALID_PARAMETER;
                }
            }

            NTSTATUS
            WINAPI
            VerifySignature(
                _In_opt_                    VOID* pPaddingInfo,
                _In_reads_bytes_(cbHash)         PUCHAR   pbHash,
                _In_                        ULONG   cbHash,
                _In_reads_bytes_(cbSignature)    PUCHAR   pbSignature,
                _In_                        ULONG   cbSignature,
                _In_                        ULONG   dwFlags
                )
            {
                if ((pbHash == nullptr && cbHash != 0) || (pbSignature == nullptr && cbSignature != 0))
                {
                    return STATUS_INVALID_PARAMETER;
                }

                if (hKey == NULL)
                {
                    return STATUS_INVALID_HANDLE;
                }

                DWORD _fCryptoFlags = 0;
                ALG_ID _uHashAlgId = 0;
                ULONG _cbExpectedHash = 0;
                if (dwFlags == BCRYPT_PAD_PKCS1)
                {
                    auto _pPkcs1Info = reinterpret_cast<const BCRYPT_PKCS1_PADDING_INFO*>(pPaddingInfo);
                    if (_pPkcs1Info == nullptr || _pPkcs1Info->pszAlgId == nullptr)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    if (!TryGetHashAlgInfo(_pPkcs1Info->pszAlgId, &_uHashAlgId, &_cbExpectedHash))
                    {
                        return STATUS_NOT_SUPPORTED;
                    }

                    if (cbHash != _cbExpectedHash)
                    {
                        return STATUS_INVALID_PARAMETER;
                    }

                    HCRYPTHASH _hHash = NULL;
                    if (!CryptCreateHash(pAlgorithm->hProv, _uHashAlgId, NULL, 0, &_hHash))
                    {
                        return BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                    }

                    if (!CryptSetHashParam(_hHash, HP_HASHVAL, pbHash, 0))
                    {
                        const auto _uLastError = GetLastError();
                        CryptDestroyHash(_hHash);
                        return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                    }

                    auto _pSignature = reinterpret_cast<BYTE*>(_malloca(cbSignature));
                    if (_pSignature == nullptr)
                    {
                        CryptDestroyHash(_hHash);
                        return STATUS_NO_MEMORY;
                    }

                    MoveAndReverse(_pSignature, pbSignature, cbSignature);
                    const auto _bVerifyResult = CryptVerifySignatureW(_hHash, _pSignature, cbSignature, hKey, nullptr, _fCryptoFlags);
                    const auto _uLastError = _bVerifyResult ? ERROR_SUCCESS : GetLastError();
                    _freea(_pSignature);
                    CryptDestroyHash(_hHash);

                    if (_bVerifyResult)
                    {
                        return STATUS_SUCCESS;
                    }

                    if (_uLastError == NTE_BAD_SIGNATURE)
                    {
                        return STATUS_INVALID_SIGNATURE;
                    }

                    return BCryptAlgorithm::CryptoErrorToNTStatus(_uLastError);
                }
                else if (dwFlags == BCRYPT_PAD_PSS)
                {
                    return STATUS_NOT_SUPPORTED;
                }
                else
                {
                    return STATUS_INVALID_PARAMETER;
                }
            }
        };

        // 密钥对算法的基类
        struct BCryptKeyPairAlgorithm : public BCryptKeyAlgorithm<BCryptKeyPairAlgorithm, BCryptKeyPair, 0, 0>
        {
            bool IsPairAlgorithm() const override
            {
                return true;
            }

            NTSTATUS WINAPI GenerateSymmetricKey(
                _Out_                               BCryptKey** _ppKey,
                _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pbKeyObject,
                _In_                                ULONG   _cbKeyObject,
                _In_reads_bytes_(_cbSecret)               PUCHAR   _pbSecret,
                _In_                                ULONG   _cbSecret,
                _In_                                ULONG   _fFlags) override
            {
                return STATUS_NOT_SUPPORTED;
            }

            NTSTATUS WINAPI GenerateKeyPair(
                _Out_   BCryptKey** _ppKey,
                _In_    ULONG _uBitLength,
                _In_    ULONG _fFlags
            )
            {
                *_ppKey = nullptr;
                auto _pCryptPairKey = (BCryptKeyPair*)internal::Alloc(sizeof(BCryptKeyPair));
                if (!_pCryptPairKey)
                {
                    return STATUS_NO_MEMORY;
                }
                new(_pCryptPairKey) BCryptKeyPair(this);

                LONG _Status = _pCryptPairKey->New(_uBitLength, _fFlags);
                if (_Status < 0)
                {
                    _pCryptPairKey->Release();
                    return _Status;
                }
                *_ppKey = _pCryptPairKey;
                return STATUS_SUCCESS;
            }

            NTSTATUS WINAPI ImportKeyPair(
                _In_opt_                        BCryptKey* _pImportKey,
                _In_z_                          LPCWSTR _szBlobType,
                _Out_                           BCryptKeyPair** _ppKey,
                _In_reads_bytes_(_cbInput)      PUCHAR  _pInput,
                _In_                            ULONG   _cbInput,
                _In_                            ULONG   _fFlags
                )
            {
                auto _pKeyPair = (BCryptKeyPair*)internal::Alloc(sizeof(BCryptKeyPair));
                if (_pKeyPair == nullptr)
                {
                    return STATUS_NO_MEMORY;
                }

                new(_pKeyPair) BCryptKeyPair(this);

                const HCRYPTKEY _hNativeImportKey = _pImportKey ? _pImportKey->hKey : NULL;
                auto _Status = STATUS_NOT_SUPPORTED;

                do
                {
                    if (StringCompareIgnoreCaseByAscii(LEGACY_RSAPRIVATE_BLOB, _szBlobType, -1) == 0
                        || StringCompareIgnoreCaseByAscii(BCRYPT_PRIVATE_KEY_BLOB, _szBlobType, -1) == 0
                        || StringCompareIgnoreCaseByAscii(LEGACY_RSAPUBLIC_BLOB, _szBlobType, -1) == 0)
                    {
                        if (!CryptImportKey(hProv, _pInput, _cbInput, _hNativeImportKey, CRYPT_EXPORTABLE, &_pKeyPair->hKey))
                        {
                            _Status = BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                            break;
                        }

                        _Status = STATUS_SUCCESS;
                        break;
                    }

                    if (StringCompareIgnoreCaseByAscii(BCRYPT_RSAPUBLIC_BLOB, _szBlobType, -1) == 0
                        || StringCompareIgnoreCaseByAscii(BCRYPT_PUBLIC_KEY_BLOB, _szBlobType, -1) == 0)
                    {
                        if (_cbInput < sizeof(BCRYPT_RSAKEY_BLOB))
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        auto _pBCryptRsaBlob = reinterpret_cast<const BCRYPT_RSAKEY_BLOB*>(_pInput);
                        if (_pBCryptRsaBlob->Magic != BCRYPT_RSAPUBLIC_MAGIC
                            || _pBCryptRsaBlob->cbPublicExp == 0
                            || _pBCryptRsaBlob->cbPublicExp > sizeof(DWORD)
                            || _pBCryptRsaBlob->cbModulus == 0
                            || _pBCryptRsaBlob->cbPrime1 != 0
                            || _pBCryptRsaBlob->cbPrime2 != 0)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const auto _cbNeed = sizeof(BCRYPT_RSAKEY_BLOB) + _pBCryptRsaBlob->cbPublicExp + _pBCryptRsaBlob->cbModulus;
                        if (_cbNeed > _cbInput)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const auto _uBitLength = _pBCryptRsaBlob->cbModulus * 8;
                        if (_pBCryptRsaBlob->BitLength != _uBitLength)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const BYTE* _pPublicExp = _pInput + sizeof(BCRYPT_RSAKEY_BLOB);
                        DWORD _uPublicExp = 0;
                        for (ULONG i = 0; i != _pBCryptRsaBlob->cbPublicExp; ++i)
                        {
                            _uPublicExp <<= 8;
                            _uPublicExp |= _pPublicExp[i];
                        }

                        if (_uPublicExp == 0)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const auto _cbLegacyBlob = sizeof(_PUBLICKEYBLOB) + _pBCryptRsaBlob->cbModulus;
                        auto _pLegacyBlob = reinterpret_cast<_PUBLICKEYBLOB*>(_malloca(_cbLegacyBlob));
                        if (_pLegacyBlob == nullptr)
                        {
                            _Status = STATUS_NO_MEMORY;
                            break;
                        }

                        _pLegacyBlob->bType = PUBLICKEYBLOB;
                        _pLegacyBlob->bVersion = CUR_BLOB_VERSION;
                        _pLegacyBlob->reserved = 0;
                        _pLegacyBlob->aiKeyAlg = pMapItem->uAlgId;
                        _pLegacyBlob->magic = 0x31415352;
                        _pLegacyBlob->bitlen = _uBitLength;
                        _pLegacyBlob->pubexp = _uPublicExp;
                        MoveAndReverse(reinterpret_cast<PBYTE>(_pLegacyBlob + 1), _pPublicExp + _pBCryptRsaBlob->cbPublicExp, _pBCryptRsaBlob->cbModulus);

                        if (!CryptImportKey(hProv, reinterpret_cast<const BYTE*>(_pLegacyBlob), _cbLegacyBlob, _hNativeImportKey, CRYPT_EXPORTABLE, &_pKeyPair->hKey))
                        {
                            _Status = BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                            // 临时 BLOB 内含公钥材料，释放前统一清零，避免残留密钥数据
                            SecureZeroMemory(_pLegacyBlob, _cbLegacyBlob);
                            _freea(_pLegacyBlob);
                            break;
                        }

                        // 临时 BLOB 内含公钥材料，释放前统一清零，避免残留密钥数据
                        SecureZeroMemory(_pLegacyBlob, _cbLegacyBlob);
                        _freea(_pLegacyBlob);
                        _Status = STATUS_SUCCESS;
                        break;
                    }

                    if (StringCompareIgnoreCaseByAscii(BCRYPT_RSAFULLPRIVATE_BLOB, _szBlobType, -1) == 0)
                    {
                        if (_cbInput < sizeof(BCRYPT_RSAKEY_BLOB))
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        auto _pBCryptRsaBlob = reinterpret_cast<const BCRYPT_RSAKEY_BLOB*>(_pInput);
                        if (_pBCryptRsaBlob->Magic != BCRYPT_RSAFULLPRIVATE_MAGIC
                            || _pBCryptRsaBlob->cbPublicExp == 0
                            || _pBCryptRsaBlob->cbPublicExp > sizeof(DWORD)
                            || _pBCryptRsaBlob->cbModulus == 0
                            || _pBCryptRsaBlob->cbPrime1 == 0
                            || _pBCryptRsaBlob->cbPrime2 == 0)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        if (_pBCryptRsaBlob->BitLength != _pBCryptRsaBlob->cbModulus * 8
                            || _pBCryptRsaBlob->cbPrime1 * 2 != _pBCryptRsaBlob->cbModulus
                            || _pBCryptRsaBlob->cbPrime2 != _pBCryptRsaBlob->cbPrime1)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const auto _cbNeed = sizeof(BCRYPT_RSAKEY_BLOB)
                            + _pBCryptRsaBlob->cbPublicExp
                            + _pBCryptRsaBlob->cbModulus
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbPrime2
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbPrime2
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbModulus;
                        if (_cbNeed > _cbInput)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const BYTE* _pPublicExp = _pInput + sizeof(BCRYPT_RSAKEY_BLOB);
                        DWORD _uPublicExp = 0;
                        for (ULONG i = 0; i != _pBCryptRsaBlob->cbPublicExp; ++i)
                        {
                            _uPublicExp <<= 8;
                            _uPublicExp |= _pPublicExp[i];
                        }

                        if (_uPublicExp == 0)
                        {
                            _Status = STATUS_INVALID_PARAMETER;
                            break;
                        }

                        const auto _cbLegacyBlob = sizeof(_PRIVATEKEYBLOB)
                            + _pBCryptRsaBlob->cbModulus
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbPrime2
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbPrime2
                            + _pBCryptRsaBlob->cbPrime1
                            + _pBCryptRsaBlob->cbModulus;
                        auto _pLegacyBlob = reinterpret_cast<_PRIVATEKEYBLOB*>(_malloca(_cbLegacyBlob));
                        if (_pLegacyBlob == nullptr)
                        {
                            _Status = STATUS_NO_MEMORY;
                            break;
                        }

                        _pLegacyBlob->bType = PRIVATEKEYBLOB;
                        _pLegacyBlob->bVersion = CUR_BLOB_VERSION;
                        _pLegacyBlob->reserved = 0;
                        _pLegacyBlob->aiKeyAlg = pMapItem->uAlgId;
                        _pLegacyBlob->magic = 0x32415352;
                        _pLegacyBlob->bitlen = _pBCryptRsaBlob->BitLength;
                        _pLegacyBlob->pubexp = _uPublicExp;

                        auto _pOut = reinterpret_cast<PBYTE>(_pLegacyBlob + 1);
                        auto _pIn = _pPublicExp + _pBCryptRsaBlob->cbPublicExp;
                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbModulus);
                        _pOut += _pBCryptRsaBlob->cbModulus;
                        _pIn += _pBCryptRsaBlob->cbModulus;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbPrime1);
                        _pOut += _pBCryptRsaBlob->cbPrime1;
                        _pIn += _pBCryptRsaBlob->cbPrime1;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbPrime2);
                        _pOut += _pBCryptRsaBlob->cbPrime2;
                        _pIn += _pBCryptRsaBlob->cbPrime2;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbPrime1);
                        _pOut += _pBCryptRsaBlob->cbPrime1;
                        _pIn += _pBCryptRsaBlob->cbPrime1;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbPrime2);
                        _pOut += _pBCryptRsaBlob->cbPrime2;
                        _pIn += _pBCryptRsaBlob->cbPrime2;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbPrime1);
                        _pOut += _pBCryptRsaBlob->cbPrime1;
                        _pIn += _pBCryptRsaBlob->cbPrime1;

                        MoveAndReverse(_pOut, _pIn, _pBCryptRsaBlob->cbModulus);

                        if (!CryptImportKey(hProv, reinterpret_cast<const BYTE*>(_pLegacyBlob), _cbLegacyBlob, _hNativeImportKey, CRYPT_EXPORTABLE, &_pKeyPair->hKey))
                        {
                            _Status = BCryptAlgorithm::CryptoErrorToNTStatus(GetLastError());
                            // 临时 BLOB 内含完整私钥材料，释放前必须清零
                            SecureZeroMemory(_pLegacyBlob, _cbLegacyBlob);
                            _freea(_pLegacyBlob);
                            break;
                        }

                        // 临时 BLOB 内含完整私钥材料，释放前必须清零
                        SecureZeroMemory(_pLegacyBlob, _cbLegacyBlob);
                        _freea(_pLegacyBlob);
                        _Status = STATUS_SUCCESS;
                        break;
                    }
                } while (false);

                if (_Status >= 0)
                {
                    // 导入路径不像 GenerateKeyPair 那样记录位长，而尺寸探测与 PAD_NONE 都需要模长，
                    // 因此统一从底层 CryptoAPI 密钥补齐（公钥、私钥 Blob 均适用）。
                    if (!TryGetRsaKeyBitLength(_pKeyPair->hKey, &_pKeyPair->uBitLength))
                    {
                        _Status = STATUS_INVALID_PARAMETER;
                    }
                }

                if (_Status < 0)
                {
                    _pKeyPair->Release();
                    return _Status;
                }
                else
                {
                    *_ppKey = _pKeyPair;
                    return STATUS_SUCCESS;
                }
            }
        };

        template<typename TargrtObject>
        bool __fastcall Is(void* _pSrc);

        template<>
        bool __fastcall Is<BCryptObject>(void* _pSrc)
        {
            auto _pBCryptObject = reinterpret_cast<BCryptObject*>(_pSrc);
            return _pBCryptObject != nullptr && _pBCryptObject->IsValid();
        }

        template<>
        bool __fastcall Is<BCryptAlgorithm>(void* _pSrc)
        {
            if (!Is<BCryptObject>(_pSrc))
                return false;

            return reinterpret_cast<BCryptObject*>(_pSrc)->IsAlgorithm();
        }

        template<>
        bool __fastcall Is<BCryptRngAlgorithm>(void* _pSrc)
        {
            if (!Is<BCryptAlgorithm>(_pSrc))
                return false;

            return reinterpret_cast<BCryptRngAlgorithm*>(_pSrc)->IsRng();
        }

        template<>
        bool __fastcall Is<BCryptHash>(void* _pSrc)
        {
            if (!Is<BCryptObject>(_pSrc))
                return false;

            return reinterpret_cast<BCryptObject*>(_pSrc)->IsHash();
        }

        template<>
        bool __fastcall Is<BCryptKey>(void* _pSrc)
        {
            if (!Is<BCryptObject>(_pSrc))
                return false;

            return reinterpret_cast<BCryptObject*>(_pSrc)->IsKey();
        }
        
        template<>
        bool __fastcall Is<BCryptKeyPair>(void* _pSrc)
        {
            if (!Is<BCryptKey>(_pSrc))
                return false;

            auto _pKey = reinterpret_cast<BCryptKey*>(_pSrc);
            return _pKey->IsKeyPair();
        }

        template<>
        bool __fastcall Is<BCryptKeyPairAlgorithm>(void* _pSrc)
        {
            if (!Is<BCryptAlgorithm>(_pSrc))
                return false;

            auto _pAlgorithm = reinterpret_cast<BCryptAlgorithm*>(_pSrc);
            return _pAlgorithm->IsPairAlgorithm();
        }
    }
#endif
}

namespace YY::Thunks
{
#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    16,
    NTSTATUS,
    WINAPI,
    BCryptOpenAlgorithmProvider,
        _Out_       BCRYPT_ALG_HANDLE* _phAlgorithm,
        _In_        LPCWSTR            _szAlgId,
        _In_opt_    LPCWSTR            _szImplementation,
        _In_        ULONG              _fFlags
        )
    {
        if (const auto _pfnBCryptOpenAlgorithmProvider = try_get_BCryptOpenAlgorithmProvider())
        {
            return _pfnBCryptOpenAlgorithmProvider(_phAlgorithm, _szAlgId, _szImplementation, _fFlags);
        }

        UNREFERENCED_PARAMETER(_szImplementation);

        if (_phAlgorithm == nullptr || _szAlgId == nullptr || (_fFlags & ~BCRYPT_ALG_HANDLE_HMAC_FLAG))
        {
            return STATUS_INVALID_PARAMETER;
        }

        static const BCryptMapItem g_Map[] =
        {
            { BCRYPT_RSA_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_RSA_KEYX, &BCryptKeyPairAlgorithm::Create },
            { BCRYPT_RSA_SIGN_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_RSA_SIGN, &BCryptKeyPairAlgorithm::Create },
            // BCRYPT_DH_ALGORITHM
            // BCRYPT_DSA_ALGORITHM
            { BCRYPT_RC2_ALGORITHM, nullptr, PROV_RSA_AES, CALG_RC2, &BCryptRC2Algorithm::Create },
            { BCRYPT_RC4_ALGORITHM, nullptr, PROV_RSA_AES, CALG_RC4, &BCryptRC4Algorithm::Create },
            { BCRYPT_AES_ALGORITHM, nullptr, PROV_RSA_AES, CALG_AES, &BCryptAESAlgorithm::Create },
            { BCRYPT_DES_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_DES, &BCryptDESAlgorithm::Create },
            // BCRYPT_DESX_ALGORITHM
            { BCRYPT_3DES_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_3DES, &BCrypt3DESAlgorithm::Create },
            { BCRYPT_3DES_112_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_3DES_112, &BCrypt3DES_112Algorithm::Create },
            { BCRYPT_MD2_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_MD2, &BCryptHashAlgorithm::Create },
            { BCRYPT_MD4_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_MD4, &BCryptHashAlgorithm::Create },
            { BCRYPT_MD5_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_MD5, &BCryptHashAlgorithm::Create },
            { BCRYPT_SHA1_ALGORITHM, nullptr, PROV_RSA_FULL, CALG_SHA1, &BCryptHashAlgorithm::Create },
            { BCRYPT_SHA256_ALGORITHM, nullptr, PROV_RSA_AES, CALG_SHA_256, &BCryptHashAlgorithm::Create },
            { BCRYPT_SHA384_ALGORITHM, nullptr, PROV_RSA_AES, CALG_SHA_384, &BCryptHashAlgorithm::Create },
            { BCRYPT_SHA512_ALGORITHM, nullptr, PROV_RSA_AES, CALG_SHA_512, &BCryptHashAlgorithm::Create },
            //#define BCRYPT_AES_GMAC_ALGORITHM               L"AES-GMAC"
            //#define BCRYPT_AES_CMAC_ALGORITHM               L"AES-CMAC"
            //#define BCRYPT_ECDSA_P256_ALGORITHM             L"ECDSA_P256"
            //#define BCRYPT_ECDSA_P384_ALGORITHM             L"ECDSA_P384"
            //#define BCRYPT_ECDSA_P521_ALGORITHM             L"ECDSA_P521"
            //#define BCRYPT_ECDH_P256_ALGORITHM              L"ECDH_P256"
            //#define BCRYPT_ECDH_P384_ALGORITHM              L"ECDH_P384"
            //#define BCRYPT_ECDH_P521_ALGORITHM              L"ECDH_P521"
            { BCRYPT_RNG_ALGORITHM, nullptr, 0, 0, &BCryptRngAlgorithm::Create },
            { BCRYPT_RNG_FIPS186_DSA_ALGORITHM, nullptr, 0, 0, &BCryptRngAlgorithm::Create },
            { BCRYPT_RNG_DUAL_EC_ALGORITHM, nullptr, 0, 0, &BCryptRngAlgorithm::Create },
        };

#if (YY_Thunks_Target < __WindowsNT5_1_SP3)
        __WarningMessage__("Windows XP SP3的Crypt开始才支持 CALG_SHA_256、CALG_SHA_384、CALG_SHA_512");
#endif

        for (auto& _Item : g_Map)
        {
            if (StringCompareIgnoreCaseByAscii(_szAlgId, _Item.szAlgName, (size_t)-1) == 0)
            {
                return _Item.pfnOpenAlgorithmProviderType(&_Item, _fFlags, reinterpret_cast<BCryptAlgorithm**>(_phAlgorithm));
            }
        }

        return STATUS_NOT_FOUND;
    }
#endif

#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    8,
    NTSTATUS,
    WINAPI,
    BCryptCloseAlgorithmProvider,
        _Inout_ BCRYPT_ALG_HANDLE _hAlgorithm,
        _In_    ULONG _fFlags)
    {
        if (auto _pfnBCryptCloseAlgorithmProvider = try_get_BCryptCloseAlgorithmProvider())
        {
            return _pfnBCryptCloseAlgorithmProvider(_hAlgorithm, _fFlags);
        }

        if (_fFlags)
            return STATUS_INVALID_PARAMETER;

        if (!Is<BCryptAlgorithm>(_hAlgorithm))
            return STATUS_INVALID_HANDLE;

        reinterpret_cast<BCryptObject*>(_hAlgorithm)->Release();
        return STATUS_SUCCESS;
    }
#endif

#if (YY_Thunks_Target < __WindowsNT6_SP2)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    // BCRYPT_USE_SYSTEM_PREFERRED_RNG：Windows Vista SP2 开始支持。
    __DEFINE_THUNK(
    bcrypt,
    16,
    NTSTATUS,
    WINAPI,
    BCryptGenRandom,
        _In_opt_                        BCRYPT_ALG_HANDLE _hAlgorithm,
        _Out_writes_bytes_(_cbBuffer)   PUCHAR _pbBuffer,
        _In_                            ULONG _cbBuffer,
        _In_                            ULONG _fFlags
        )
    {
        if (auto _pfnBCryptGenRandom = try_get_BCryptGenRandom())
        {
#if (YY_Thunks_Target < __WindowsNT6_SP2)
            if ((_fFlags & BCRYPT_USE_SYSTEM_PREFERRED_RNG) && _hAlgorithm == NULL && internal::GetSystemVersion() < __WindowsNT6_SP2)
            {
                // Windows Vista SP2 之前不支持 BCRYPT_USE_SYSTEM_PREFERRED_RNG，改为使用进程内共享的 RNG 算法句柄。
                auto _pSharedData = GetYY_ThunksSharedData();
                _hAlgorithm = (BCRYPT_ALG_HANDLE)_pSharedData->hBCryptSystemPreferredRngAlgorithm;
                if (!_hAlgorithm)
                {
#if (YY_Thunks_Target < __WindowsNT6)
                    const auto BCryptOpenAlgorithmProvider =  try_get_BCryptOpenAlgorithmProvider();
                    const auto BCryptCloseAlgorithmProvider = try_get_BCryptCloseAlgorithmProvider();
#endif // YY_Thunks_Target < __WindowsNT6
                    if (!BCryptOpenAlgorithmProvider)
                    {
                        internal::RaiseStatus(STATUS_NOT_IMPLEMENTED);
                        return STATUS_NOT_IMPLEMENTED;
                    }

                    LONG _Status = BCryptOpenAlgorithmProvider(&_hAlgorithm, BCRYPT_RNG_ALGORITHM, nullptr, 0);
                    if (_Status < 0)
                        return _Status;

                    if (!_hAlgorithm)
                        return STATUS_UNSUCCESSFUL;

                    const auto _hLastRngAlgorithm = (BCRYPT_ALG_HANDLE)InterlockedCompareExchangePointer(&_pSharedData->hBCryptSystemPreferredRngAlgorithm, _hAlgorithm, nullptr);
                    if (_hLastRngAlgorithm)
                    {
                        // 其他线程或模块已经创建，使用它并释放我们多创建的这个。
                        BCryptCloseAlgorithmProvider(_hAlgorithm, 0);
                        _hAlgorithm = _hLastRngAlgorithm;
                    }
                }

                _fFlags &= ~BCRYPT_USE_SYSTEM_PREFERRED_RNG;
            }
#endif // YY_Thunks_Target < __WindowsNT6_SP2

            return _pfnBCryptGenRandom(_hAlgorithm, _pbBuffer, _cbBuffer, _fFlags);
        }

#if (YY_Thunks_Target < __WindowsNT6)
        if (_pbBuffer == nullptr)
            return STATUS_INVALID_PARAMETER;
        if (_cbBuffer == 0)
            return STATUS_SUCCESS;

        if (_fFlags & BCRYPT_USE_SYSTEM_PREFERRED_RNG)
        {
            if(_hAlgorithm != NULL)
                return STATUS_INVALID_PARAMETER;
        }
        else
        {
            if (!Is<BCryptRngAlgorithm>(_hAlgorithm))
            {
                return STATUS_INVALID_HANDLE;
            }
        }

        // 此函数内部其实就是用了Crypt API，所以针对Windows XP就直接使用它了。
        const auto _pfnRtlGenRandom = try_get_SystemFunction036();
        if (!_pfnRtlGenRandom)
        {
            internal::RaiseStatus(STATUS_NOT_IMPLEMENTED);
            return STATUS_NOT_IMPLEMENTED;
        }
            
        if (_pfnRtlGenRandom(_pbBuffer, _cbBuffer))
            return STATUS_SUCCESS;
        else
            return STATUS_UNSUCCESSFUL;
#else // YY_Thunks_Target >= __WindowsNT6
        // Vista 以上系统一定存在 BCryptGenRandom。
        return STATUS_NOT_IMPLEMENTED;
#endif // YY_Thunks_Target >= __WindowsNT6
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    24,
    NTSTATUS,
    WINAPI,
    BCryptGetProperty,
        _In_                                        BCRYPT_HANDLE   hObject,
        _In_z_                                      LPCWSTR pszProperty,
        _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
        _In_                                        ULONG   cbOutput,
        _Out_                                       ULONG   *pcbResult,
        _In_                                        ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptGetProperty = try_get_BCryptGetProperty())
        {
            return _pfnBCryptGetProperty(hObject, pszProperty, pbOutput, cbOutput, pcbResult, dwFlags);
        }
            
        if(pszProperty == nullptr || dwFlags)
            return STATUS_INVALID_PARAMETER;

        if (!Is<BCryptObject>(hObject))
        {
            return STATUS_INVALID_HANDLE;
        }
            
        return reinterpret_cast<BCryptObject*>(hObject)->GetProperty(pszProperty, pbOutput, cbOutput, pcbResult, dwFlags);
    }
#endif
        

#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    20,
    NTSTATUS,
    WINAPI,
    BCryptSetProperty,
        _Inout_                 BCRYPT_HANDLE _hObject,
        _In_z_                  LPCWSTR _szProperty,
        _In_reads_bytes_(cbInput)    PUCHAR   _pInput,
        _In_                    ULONG   _cbInput,
        _In_                    ULONG   _fFlags
        )
    {
        if (const auto _pfnBCryptSetProperty = try_get_BCryptSetProperty())
        {
            return _pfnBCryptSetProperty(_hObject, _szProperty, _pInput, _cbInput, _fFlags);
        }

        if(_szProperty == nullptr || _fFlags)
            return STATUS_INVALID_PARAMETER;

        if (!Is<BCryptObject>(_hObject))
        {
            return STATUS_INVALID_HANDLE;
        }
            
        return reinterpret_cast<BCryptObject*>(_hObject)->SetProperty(_szProperty, _pInput, _cbInput, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    28,
    NTSTATUS,
    WINAPI,
    BCryptCreateHash,
        _Inout_                             BCRYPT_ALG_HANDLE   hAlgorithm,
        _Out_                               BCRYPT_HASH_HANDLE  *phHash,
        _Out_writes_bytes_all_opt_(cbHashObject) PUCHAR   pbHashObject,
        _In_                                ULONG   cbHashObject,
        _In_reads_bytes_opt_(cbSecret)           PUCHAR   pbSecret,   // optional
        _In_                                ULONG   cbSecret,   // optional
        _In_                                ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptCreateHash = try_get_BCryptCreateHash())
        {
            return _pfnBCryptCreateHash(hAlgorithm, phHash, pbHashObject, cbHashObject, pbSecret, cbSecret, dwFlags);
        }

        if ((cbHashObject && pbHashObject == nullptr) || dwFlags || phHash == nullptr)
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (!Is<BCryptAlgorithm>(hAlgorithm))
        {
            return STATUS_INVALID_HANDLE;
        }

        return reinterpret_cast<BCryptAlgorithm*>(hAlgorithm)->CreateHash(reinterpret_cast<BCryptHash**>(phHash), pbHashObject, cbHashObject, pbSecret, cbSecret, dwFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    16,
    NTSTATUS,
    WINAPI,
    BCryptHashData,
        _Inout_                 BCRYPT_HASH_HANDLE  hHash,
        _In_reads_bytes_(cbInput)    PUCHAR   pbInput,
        _In_                    ULONG   cbInput,
        _In_                    ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptHashData = try_get_BCryptHashData())
        {
            return _pfnBCryptHashData(hHash, pbInput, cbInput, dwFlags);
        }

        if(dwFlags)
            return STATUS_INVALID_PARAMETER;

        if (!Is<BCryptHash>(hHash))
            return STATUS_INVALID_HANDLE;

        return reinterpret_cast<BCryptHash*>(hHash)->HashData(pbInput, cbInput, dwFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    16,
    NTSTATUS,
    WINAPI,
    BCryptFinishHash,
        _Inout_                     BCRYPT_HASH_HANDLE hHash,
        _Out_writes_bytes_all_(cbOutput) PUCHAR   pbOutput,
        _In_                        ULONG   cbOutput,
        _In_                        ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptFinishHash = try_get_BCryptFinishHash())
        {
            return _pfnBCryptFinishHash(hHash, pbOutput, cbOutput, dwFlags);
        }

        if(dwFlags)
            return STATUS_INVALID_PARAMETER;

        if (!Is<BCryptHash>(hHash))
            return STATUS_INVALID_HANDLE;

        return reinterpret_cast<BCryptHash*>(hHash)->FinishHash(pbOutput, cbOutput, dwFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用|UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    4,
    NTSTATUS,
    WINAPI,
    BCryptDestroyHash,
        _Inout_ BCRYPT_HASH_HANDLE hHash)
    {
        if (const auto _pfnBCryptDestroyHash = try_get_BCryptDestroyHash())
        {
            return _pfnBCryptDestroyHash(hHash);
        }

        if (!Is<BCryptHash>(hHash))
            return STATUS_INVALID_PARAMETER;

        reinterpret_cast<BCryptHash*>(hHash)->Release();
        return STATUS_SUCCESS;
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6_1)

    // 最低受支持的客户端	Windows 7 [桌面应用 |UWP 应用]
    // 最低受支持的服务器	Windows Server 2008 R2[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    40,
    NTSTATUS,
    WINAPI,
    BCryptDeriveKeyPBKDF2,
        _In_                                 BCRYPT_ALG_HANDLE   hPrf,
        _In_reads_bytes_opt_( cbPassword )   PUCHAR              pbPassword,
        _In_                                 ULONG               cbPassword,
        _In_reads_bytes_opt_( cbSalt )       PUCHAR              pbSalt,
        _In_                                 ULONG               cbSalt,
        _In_                                 ULONGLONG           cIterations,
        _Out_writes_bytes_( cbDerivedKey )   PUCHAR              pbDerivedKey,
        _In_                                 ULONG               cbDerivedKey,
        _In_                                 ULONG               dwFlags
        )
    {
        if (const auto _pfnBCryptDeriveKeyPBKDF2 = try_get_BCryptDeriveKeyPBKDF2())
        {
            return _pfnBCryptDeriveKeyPBKDF2(hPrf, pbPassword, cbPassword, pbSalt, cbSalt, cIterations, pbDerivedKey, cbDerivedKey, dwFlags);
        }
            
        // 实现参考微软 bcrypt.BCryptDeriveKeyPBKDF2 函数
        if ((pbPassword == nullptr && cbPassword) || (pbSalt == nullptr && cbSalt) || cIterations == 0 || pbDerivedKey == nullptr || cbDerivedKey == 0)
        {
            return STATUS_INVALID_PARAMETER;
        }

        --cIterations;

        ULONG _cbResult = 0;

        // Windows 7 开始才支持BCRYPT_IS_KEYED_HASH，因此这里就不做判断了，跟微软原版存在略微差异。

        DWORD _uHashLength = 0;
        int _Status = ::BCryptGetProperty(hPrf, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&_uHashLength), sizeof(_uHashLength), &_cbResult, 0);
        if (_Status < 0)
        {
            return _Status;
        }
        constexpr auto kMaxHashLength = 512 / 8;
        if (kMaxHashLength < _uHashLength)
        {
            return STATUS_INVALID_PARAMETER;
        }

        DWORD _uObjectLength = 0;
        _Status = ::BCryptGetProperty(hPrf, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&_uObjectLength), sizeof(_uObjectLength), &_cbResult, 0);
        if (_Status < 0)
        {
            return _Status;
        }

        auto _pObjectHashBuffer = (PUCHAR)_malloca(_uObjectLength);
        if (!_pObjectHashBuffer)
        {
            return STATUS_NO_MEMORY;
        }

        // 这个循环等效于 微软 bcrypt.GetPBKDF2Block 函数
        BCRYPT_HASH_HANDLE hHash = nullptr;
        for (DWORD _uBlockCount = 1; cbDerivedKey; ++_uBlockCount)
        {
            _Status = ::BCryptCreateHash(hPrf, &hHash, _pObjectHashBuffer, _uObjectLength, pbPassword, cbPassword, 0);
            if (_Status < 0)
                goto __END;
            _Status = ::BCryptHashData(hHash, pbSalt, cbSalt, 0);
            if (_Status < 0)
                goto __END;

            // 将 _uBlockCount 的字节序颠倒（大端模式）
            DWORD _uReverseBytes = (_uBlockCount << 24);
            _uReverseBytes |= (_uBlockCount << 8) & 0x00FF0000;
            _uReverseBytes |= (_uBlockCount >> 8) & 0x0000FF00;
            _uReverseBytes |= (_uBlockCount >> 24);

            _Status = ::BCryptHashData(hHash, (PUCHAR)&_uReverseBytes, sizeof(_uReverseBytes), 0);
            if (_Status < 0)
                goto __END;

            BYTE _TempHash[kMaxHashLength];
            _Status = ::BCryptFinishHash(hHash, _TempHash, _uHashLength, 0);
            if (_Status < 0)
                goto __END;
            ::BCryptDestroyHash(hHash);
            hHash = NULL;

            BYTE _BlockHash[kMaxHashLength];
            memcpy(_BlockHash, _TempHash, _uHashLength);

            for (auto _uIterationCount = cIterations; _uIterationCount; --_uIterationCount)
            {
                _Status = ::BCryptCreateHash(hPrf, &hHash, _pObjectHashBuffer, _uObjectLength, pbPassword, cbPassword, 0);
                if (_Status < 0)
                    goto __END;

                _Status = ::BCryptHashData(hHash, _TempHash, _uHashLength, 0);
                if (_Status < 0)
                    goto __END;

                _Status = ::BCryptFinishHash(hHash, _TempHash, _uHashLength, 0);
                if (_Status < 0)
                    goto __END;

                ::BCryptDestroyHash(hHash);
                hHash = NULL;

                for (auto i = 0; i != _uHashLength; ++i)
                {
                    _BlockHash[i] ^= _TempHash[i];
                }
            }

            if (cbDerivedKey > _uHashLength)
            {
                memcpy(pbDerivedKey, _BlockHash, _uHashLength);
                pbDerivedKey += _uHashLength;
                cbDerivedKey -= _uHashLength;
            }
            else
            {
                memcpy(pbDerivedKey, _BlockHash, cbDerivedKey);
                break;
            }
        }

        _Status = STATUS_SUCCESS;

    __END:

        if(hHash)
            ::BCryptDestroyHash(hHash);

        if (_pObjectHashBuffer)
            _freea(_pObjectHashBuffer);
        return _Status;
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6_1)

    // 最低受支持的客户端	Windows 7 [桌面应用 |UWP 应用]
    // 最低受支持的服务器	Windows Server 2008 R2[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    20,
    NTSTATUS,
    WINAPI,
    BCryptDeriveKeyCapi,
        _In_                            BCRYPT_HASH_HANDLE  hHash,
        _In_opt_                        BCRYPT_ALG_HANDLE   hTargetAlg,
        _Out_writes_bytes_( cbDerivedKey )    PUCHAR              pbDerivedKey,
        _In_                            ULONG               cbDerivedKey,
        _In_                            ULONG               dwFlags
        )
    {
        if (const auto _pfnBCryptDeriveKeyCapi = try_get_BCryptDeriveKeyCapi())
        {
            return _pfnBCryptDeriveKeyCapi(hHash, hTargetAlg, pbDerivedKey, cbDerivedKey, dwFlags);
        }

        if (dwFlags != 0 || (pbDerivedKey == nullptr && cbDerivedKey))
        {
            return STATUS_INVALID_PARAMETER;
        }

        ULONG _cbResult = 0;
        DWORD _uHashLength = 0;
        int _Status = ::BCryptGetProperty(hHash, BCRYPT_HASH_LENGTH, (PUCHAR)&_uHashLength, sizeof(_uHashLength), &_cbResult, 0);
        if (_Status < 0)
            return _Status;

        constexpr auto kMaxHashLength = 512 / 8;
        if (kMaxHashLength < _uHashLength || _uHashLength * 2 < cbDerivedKey)
        {
            return STATUS_INVALID_PARAMETER;
        }

        UCHAR _Hash[kMaxHashLength * 2];
        _Status = BCryptFinishHash(hHash, _Hash, _uHashLength, 0);
        if (_Status < 0)
            return _Status;

        auto v19 = _uHashLength < cbDerivedKey;

        wchar_t szAlgorithmNameBuffer[4];
        if (hTargetAlg && cbDerivedKey == 16 && _uHashLength < 32
            && BCryptGetProperty(hTargetAlg, BCRYPT_ALGORITHM_NAME, (PUCHAR)szAlgorithmNameBuffer, sizeof(szAlgorithmNameBuffer), &_cbResult, 0) >= 0
            && StringCompareIgnoreCaseByAscii(szAlgorithmNameBuffer, L"AES", -1) == 0)
        {
            v19 = true;
        }

        if (!v19)
        {
            memcpy(pbDerivedKey, _Hash, cbDerivedKey);
            return STATUS_SUCCESS;
        }

        UCHAR _FirstHash[kMaxHashLength];
        UCHAR _SecondHash[kMaxHashLength];

        memset(_FirstHash, 0x36, sizeof(_FirstHash));
        memset(_SecondHash, 0x5C, sizeof(_SecondHash));

        for (DWORD i = 0; i != _uHashLength; ++i)
        {
            _FirstHash[i] ^= _Hash[i];
            _SecondHash[i] ^= _Hash[i];
        }

        BCRYPT_ALG_HANDLE hProvider;
        _Status = BCryptGetProperty(hHash, BCRYPT_PROVIDER_HANDLE, (PUCHAR)&hProvider, sizeof(hProvider), &_cbResult, 0);
        if (_Status < 0)
            return _Status;

        DWORD _cbHashObjectLength = 0;
        _Status = BCryptGetProperty(hProvider, BCRYPT_OBJECT_LENGTH, (PUCHAR)&_cbHashObjectLength, sizeof(_cbHashObjectLength), &_cbResult, 0);
        if (_Status < 0)
            return _Status;

        auto _pHashObjectBuffer = (PUCHAR)_malloca(_cbHashObjectLength);
        if (!_pHashObjectBuffer)
            return STATUS_NO_MEMORY;

        BCRYPT_HASH_HANDLE hHash2 = NULL;
        do
        {
            _Status = BCryptCreateHash(hProvider, &hHash2, _pHashObjectBuffer, _cbHashObjectLength, nullptr, 0, 0);
            if (_Status < 0)
                break;

            _Status = BCryptHashData(hHash2, _FirstHash, sizeof(_FirstHash), 0);
            if (_Status < 0)
                break;

            _Status = BCryptFinishHash(hHash2, _Hash, _uHashLength, 0);
            if (_Status < 0)
                break;
            BCryptDestroyHash(hHash2);
            hHash2 = NULL;

            _Status = BCryptCreateHash(hProvider, &hHash2, _pHashObjectBuffer, _cbHashObjectLength, nullptr, 0, 0);
            if (_Status < 0)
                break;

            _Status = BCryptHashData(hHash2, _SecondHash, sizeof(_SecondHash), 0);
            if (_Status < 0)
                break;

            _Status = BCryptFinishHash(hHash2, _Hash + _uHashLength, _uHashLength, 0);
            if (_Status < 0)
                break;

            memcpy(pbDerivedKey, _Hash, cbDerivedKey);
            _Status = STATUS_SUCCESS;

        } while (false);

        if (hHash2)
            BCryptDestroyHash(hHash2);

        if (_pHashObjectBuffer)
            _freea(_pHashObjectBuffer);
        return _Status;
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    40,
    NTSTATUS,
    WINAPI,
    BCryptEncrypt,
        _Inout_                                     BCRYPT_KEY_HANDLE _hKey,
        _In_reads_bytes_opt_(_cbInput)                    PUCHAR   _pInput,
        _In_                                        ULONG   _cbInput,
        _In_opt_                                    VOID    *_pPaddingInfo,
        _Inout_updates_bytes_opt_(_cbIV)                    PUCHAR   _pIV,
        _In_                                        ULONG   _cbIV,
        _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
        _In_                                        ULONG   _cbOutput,
        _Out_                                       ULONG   *_pcbResult,
        _In_                                        ULONG   _fFlags)
    {
        if (const auto _pfnBCryptEncrypt = try_get_BCryptEncrypt())
        {
            return _pfnBCryptEncrypt(_hKey, _pInput, _cbInput, _pPaddingInfo, _pIV, _cbIV, _pOutput, _cbOutput, _pcbResult, _fFlags);
        }

        if (!Is<BCryptKey>(_hKey))
        {
            return STATUS_INVALID_HANDLE;
        }

        return reinterpret_cast<BCryptKey*>(_hKey)->Encrypt(_pInput, _cbInput, _pPaddingInfo, _pIV, _cbIV, _pOutput, _cbOutput, _pcbResult, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    40,
    NTSTATUS,
    WINAPI,
    BCryptDecrypt,
        _Inout_                                     BCRYPT_KEY_HANDLE _hKey,
        _In_reads_bytes_opt_(_cbInput)              PUCHAR _pInput,
        _In_                                        ULONG _cbInput,
        _In_opt_                                    VOID* _pPaddingInfo,
        _Inout_updates_bytes_opt_(_cbIV)            PUCHAR _pIV,
        _In_                                        ULONG _cbIV,
        _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR _pOutput,
        _In_                                        ULONG _cbOutput,
        _Out_                                       ULONG* _pcbResult,
        _In_                                        ULONG _fFlags
        )
    {
        if (const auto _pfnBCryptDecrypt = try_get_BCryptDecrypt())
        {
            return _pfnBCryptDecrypt(_hKey, _pInput, _cbInput, _pPaddingInfo, _pIV, _cbIV, _pOutput, _cbOutput, _pcbResult, _fFlags);
        }
            
        if (!Is<BCryptKey>(_hKey))
        {
            return STATUS_INVALID_HANDLE;
        }

        return reinterpret_cast<BCryptKey*>(_hKey)->Decrypt(_pInput, _cbInput, _pPaddingInfo, _pIV, _cbIV, _pOutput, _cbOutput, _pcbResult, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    28,
    NTSTATUS,
    WINAPI,
    BCryptGenerateSymmetricKey,
        _Inout_                             BCRYPT_ALG_HANDLE _hAlgorithm,
        _Out_                               BCRYPT_KEY_HANDLE * _phKey,
        _Out_writes_bytes_all_opt_(cbKeyObject)  PUCHAR _pKeyObject,
        _In_                                ULONG _cbKeyObject,
        _In_reads_bytes_(cbSecret)               PUCHAR _pSecret,
        _In_                                ULONG _cbSecret,
        _In_                                ULONG _fFlags
        )
    {
        if (const auto _pfnBCryptGenerateSymmetricKey = try_get_BCryptGenerateSymmetricKey())
        {
            return _pfnBCryptGenerateSymmetricKey(_hAlgorithm, _phKey, _pKeyObject, _cbKeyObject, _pSecret, _cbSecret, _fFlags);
        }
            
        if (_fFlags)
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (!Is<BCryptAlgorithm>(_hAlgorithm))
        {
            return STATUS_INVALID_HANDLE;
        }

        return reinterpret_cast<BCryptAlgorithm*>(_hAlgorithm)->GenerateSymmetricKey(reinterpret_cast<BCryptKey**>(_phKey), _pKeyObject, _cbKeyObject, _pSecret, _cbSecret, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    4,
    NTSTATUS,
    WINAPI,
    BCryptDestroyKey,
        _Inout_ BCRYPT_KEY_HANDLE _hKey
        )
    {
        if (const auto _pfnBCryptDestroyKey = try_get_BCryptDestroyKey())
        {
            return _pfnBCryptDestroyKey(_hKey);
        }
            
        if (!Is<BCryptKey>(_hKey))
            return STATUS_INVALID_HANDLE;

        reinterpret_cast<BCryptKey*>(_hKey)->Release();
        return STATUS_SUCCESS;
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    28,
    NTSTATUS,
    WINAPI,
    BCryptExportKey,
        _In_                                        BCRYPT_KEY_HANDLE   _hKey,
        _In_opt_                                    BCRYPT_KEY_HANDLE   _hExportKey,
        _In_z_                                      LPCWSTR _szBlobType,
        _Out_writes_bytes_to_opt_(_cbOutput, *_pcbResult) PUCHAR   _pOutput,
        _In_                                        ULONG   _cbOutput,
        _Out_                                       ULONG*  _pcbResult,
        _In_                                        ULONG   _fFlags
        )
    {
        if (const auto _pfnBCryptExportKey = try_get_BCryptExportKey())
        {
            return _pfnBCryptExportKey(_hKey, _hExportKey, _szBlobType, _pOutput, _cbOutput, _pcbResult, _fFlags);
        }
            
        if (!Is<BCryptKey>(_hKey))
            return STATUS_INVALID_HANDLE;

        if(_hExportKey && Is<BCryptKey>(_hExportKey) == false)
            return STATUS_INVALID_HANDLE;

        return reinterpret_cast<BCryptKey*>(_hKey)->ExportKey(reinterpret_cast<BCryptKey*>(_hExportKey), _szBlobType, _pOutput, _cbOutput, _pcbResult, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    36,
    NTSTATUS,
    WINAPI,
    BCryptImportKey,
        _In_                                BCRYPT_ALG_HANDLE _hAlgorithm,
        _In_opt_                            BCRYPT_KEY_HANDLE _hImportKey,
        _In_z_                              LPCWSTR _szBlobType,
        _Out_                               BCRYPT_KEY_HANDLE* _phKey,
        _Out_writes_bytes_all_opt_(_cbKeyObject)  PUCHAR   _pKeyObject,
        _In_                                ULONG   _cbKeyObject,
        _In_reads_bytes_(_cbInput)                PUCHAR   _pInput,
        _In_                                ULONG   _cbInput,
        _In_                                ULONG   _fFlags
        )
    {
        if (const auto _pfnBCryptImportKey = try_get_BCryptImportKey())
        {
            return _pfnBCryptImportKey(_hAlgorithm, _hImportKey, _szBlobType, _phKey, _pKeyObject, _cbKeyObject, _pInput, _cbInput, _fFlags);
        }
            
        if (!Is<BCryptAlgorithm>(_hAlgorithm))
            return STATUS_INVALID_HANDLE;

        if(_hImportKey && Is<BCryptKey>(_hImportKey) == false)
            return STATUS_INVALID_HANDLE;

        return reinterpret_cast<BCryptAlgorithm*>(_hAlgorithm)->ImportKey(
            reinterpret_cast<BCryptKey*>(_hImportKey),
            _szBlobType,
            reinterpret_cast<BCryptKey**>(_phKey),
            _pKeyObject,
            _cbKeyObject,
            _pInput,
            _cbInput,
            _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    16,
    NTSTATUS,
    WINAPI,
    BCryptGenerateKeyPair,
        _Inout_ BCRYPT_ALG_HANDLE _hAlgorithm,
        _Out_   BCRYPT_KEY_HANDLE * _phKey,
        _In_    ULONG _uBitLength,
        _In_    ULONG _fFlags
        )
    {
        if (const auto _pfnBCryptGenerateKeyPair = try_get_BCryptGenerateKeyPair())
        {
            return _pfnBCryptGenerateKeyPair(_hAlgorithm, _phKey, _uBitLength, _fFlags);
        }

        if (!Is<BCryptAlgorithm>(_hAlgorithm))
            return STATUS_INVALID_HANDLE;

        if (!Is<BCryptKeyPairAlgorithm>(_hAlgorithm))
            return STATUS_NOT_SUPPORTED;

        return reinterpret_cast<BCryptKeyPairAlgorithm*>(_hAlgorithm)->GenerateKeyPair(reinterpret_cast<BCryptKey**>(_phKey), _uBitLength, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    8,
    NTSTATUS,
    WINAPI,
    BCryptFinalizeKeyPair,
        _Inout_ BCRYPT_KEY_HANDLE _hKey,
        _In_    ULONG _fFlags
        )
    {
        if (const auto _pfnBCryptFinalizeKeyPair = try_get_BCryptFinalizeKeyPair())
        {
            return _pfnBCryptFinalizeKeyPair(_hKey, _fFlags);
        }
        
        if (_fFlags)
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (!Is<BCryptKey>(_hKey))
        {
            return STATUS_INVALID_HANDLE;
        }

        auto _pKey = reinterpret_cast<BCryptKey*>(_hKey);
        if (!Is<BCryptKeyPairAlgorithm>(_pKey->pAlgorithm))
        {
            return STATUS_NOT_SUPPORTED;
        }

        if (_pKey->hKey == NULL)
        {
            return STATUS_INVALID_HANDLE;
        }

        return STATUS_SUCCESS;
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    28,
    NTSTATUS,
    WINAPI,
    BCryptImportKeyPair,
        _In_                            BCRYPT_ALG_HANDLE _hAlgorithm,
        _In_opt_                        BCRYPT_KEY_HANDLE _hImportKey,
        _In_z_                          LPCWSTR _szBlobType,
        _Out_                           BCRYPT_KEY_HANDLE* _phKey,
        _In_reads_bytes_(_cbInput)      PUCHAR  _pInput,
        _In_                            ULONG   _cbInput,
        _In_                            ULONG   _fFlags
        )
    {
        if (const auto _pfnBCryptImportKeyPair = try_get_BCryptImportKeyPair())
        {
            return _pfnBCryptImportKeyPair(_hAlgorithm, _hImportKey, _szBlobType, _phKey, _pInput, _cbInput, _fFlags);
        }
        
        if (_phKey == nullptr || _szBlobType == nullptr || (_pInput == nullptr && _cbInput != 0) || _fFlags)
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (!Is<BCryptAlgorithm>(_hAlgorithm))
        {
            return STATUS_INVALID_HANDLE;
        }

        if (_hImportKey && !Is<BCryptKey>(_hImportKey))
        {
            return STATUS_INVALID_HANDLE;
        }

        if (!Is<BCryptKeyPairAlgorithm>(_hAlgorithm))
        {
            return STATUS_NOT_SUPPORTED;
        }

        *_phKey = nullptr;
        auto _pKeyPairAlgorithm = reinterpret_cast<BCryptKeyPairAlgorithm*>(_hAlgorithm);
        return _pKeyPairAlgorithm->ImportKeyPair(reinterpret_cast<BCryptKey*>(_hImportKey), _szBlobType, reinterpret_cast<BCryptKeyPair**>(_phKey), _pInput, _cbInput, _fFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    32,
    NTSTATUS,
    WINAPI,
    BCryptSignHash,
        _In_                                        BCRYPT_KEY_HANDLE   hKey,
        _In_opt_                                    VOID    *pPaddingInfo,
        _In_reads_bytes_(cbInput)                        PUCHAR   pbInput,
        _In_                                        ULONG   cbInput,
        _Out_writes_bytes_to_opt_(cbOutput, *pcbResult) PUCHAR   pbOutput,
        _In_                                        ULONG   cbOutput,
        _Out_                                       ULONG   *pcbResult,
        _In_                                        ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptSignHash = try_get_BCryptSignHash())
        {
            return _pfnBCryptSignHash(hKey, pPaddingInfo, pbInput, cbInput, pbOutput, cbOutput, pcbResult, dwFlags);
        }

        if (pcbResult == nullptr || (pbInput == nullptr && cbInput != 0))
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (!Is<BCryptKey>(hKey))
        {
            return STATUS_INVALID_HANDLE;
        }
        
        if (!Is<BCryptKeyPair>(hKey))
        {
            return STATUS_NOT_SUPPORTED;
        }

        auto _pKey = reinterpret_cast<BCryptKeyPair*>(hKey);
        return _pKey->SignHash(pPaddingInfo, pbInput, cbInput, pbOutput, cbOutput, pcbResult, dwFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低受支持的客户端	Windows Vista [桌面应用 | UWP 应用]
    // 最低受支持的服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    bcrypt,
    28,
    NTSTATUS,
    WINAPI,
    BCryptVerifySignature,
        _In_                        BCRYPT_KEY_HANDLE   hKey,
        _In_opt_                    VOID    *pPaddingInfo,
        _In_reads_bytes_(cbHash)         PUCHAR   pbHash,
        _In_                        ULONG   cbHash,
        _In_reads_bytes_(cbSignature)    PUCHAR   pbSignature,
        _In_                        ULONG   cbSignature,
        _In_                        ULONG   dwFlags
        )
    {
        if (const auto _pfnBCryptVerifySignature = try_get_BCryptVerifySignature())
        {
            return _pfnBCryptVerifySignature(hKey, pPaddingInfo, pbHash, cbHash, pbSignature, cbSignature, dwFlags);
        }

        if (!Is<BCryptKey>(hKey))
        {
            return STATUS_INVALID_HANDLE;
        }

        if (!Is<BCryptKeyPair>(hKey))
        {
            return STATUS_NOT_SUPPORTED;
        }

        auto _pKey = reinterpret_cast<BCryptKeyPair*>(hKey);
        return _pKey->VerifySignature(pPaddingInfo, pbHash, cbHash, pbSignature, cbSignature, dwFlags);
    }
#endif


#if (YY_Thunks_Target < __WindowsNT6)

    // 最低支持的客户端	Windows Vista [桌面应用 |UWP 应用]
    // 支持的最低服务器	Windows Server 2008[桌面应用 | UWP 应用]
    __DEFINE_THUNK(
    crypt32,
    20,
    BOOL,
    WINAPI,
    CryptImportPublicKeyInfoEx2,
        _In_ DWORD dwCertEncodingType,
        _In_ PCERT_PUBLIC_KEY_INFO pInfo,
        _In_ DWORD dwFlags,
        _In_opt_ void* pvAuxInfo,
        _Out_ BCRYPT_KEY_HANDLE* phKey
        )
    {
        if (const auto _pfnCryptImportPublicKeyInfoEx2 = try_get_CryptImportPublicKeyInfoEx2())
        {
            return _pfnCryptImportPublicKeyInfoEx2(dwCertEncodingType, pInfo, dwFlags, pvAuxInfo, phKey);
        }

        if (!phKey)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        *phKey = nullptr;

        if (pInfo == nullptr || pInfo->Algorithm.pszObjId == nullptr)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        LPCWSTR _szBCryptAlgId = nullptr;

        if (strcmp(pInfo->Algorithm.pszObjId, szOID_RSA_RSA) == 0)
        {
            _szBCryptAlgId = BCRYPT_RSA_ALGORITHM;
        }
        else if (strcmp(pInfo->Algorithm.pszObjId, szOID_RSA_SSA_PSS) == 0)
        {
            _szBCryptAlgId = BCRYPT_RSA_SIGN_ALGORITHM;
        }
        else if (strcmp(pInfo->Algorithm.pszObjId, szOID_RSAES_OAEP) == 0)
        {
            _szBCryptAlgId = BCRYPT_RSA_ALGORITHM;
        }
        else
        {
            SetLastError(ERROR_NOT_SUPPORTED);
            return FALSE;
        }

        BCRYPT_ALG_HANDLE _hBCryptAlg = nullptr;
        LONG _Status = ::BCryptOpenAlgorithmProvider(&_hBCryptAlg, _szBCryptAlgId, nullptr, 0);
        if (_Status < 0)
        {
            internal::BaseSetLastNTError(_Status);
            return FALSE;
        }

        if (!Is<BCryptAlgorithm>(_hBCryptAlg))
        {
            ::BCryptCloseAlgorithmProvider(_hBCryptAlg, 0);
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        auto _pBCryptAlgorithm = reinterpret_cast<BCryptAlgorithm*>(_hBCryptAlg);
        HCRYPTKEY _hLegacyKey = 0;    
        if (!CryptImportPublicKeyInfoEx(_pBCryptAlgorithm->hProv, dwCertEncodingType, pInfo, _pBCryptAlgorithm->pMapItem->uAlgId, 0, pvAuxInfo, &_hLegacyKey))
        {
            const auto _uLastError = GetLastError();
            ::BCryptCloseAlgorithmProvider(_hBCryptAlg, 0);
            SetLastError(_uLastError);
            return FALSE;
        }

        auto _pKeyPair = internal::New<BCryptKeyPair>(_pBCryptAlgorithm);
        if (_pKeyPair == nullptr)
        {
            CryptDestroyKey(_hLegacyKey);
            ::BCryptCloseAlgorithmProvider(_hBCryptAlg, 0);
            SetLastError(ERROR_OUTOFMEMORY);
            return FALSE;
        }

        _pKeyPair->hKey = _hLegacyKey;
        // 该路径同样直接构造密钥对象，必须补齐位长，PAD_NONE 与尺寸探测都依赖它
        if (!TryGetRsaKeyBitLength(_pKeyPair->hKey, &_pKeyPair->uBitLength))
        {
            _pKeyPair->Release();
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        *phKey = reinterpret_cast<BCRYPT_KEY_HANDLE>(_pKeyPair);
        return TRUE;
    }
#endif
}
