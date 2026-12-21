#include "pch.h"
#include "Thunks/bcrypt.hpp"

#include <vector>

#pragma comment(lib, "bcrypt.lib")

EXTERN_C extern uint64_t g_uSystemVersion;

CStringW GetStringHex(const BYTE* _pData, DWORD _cbData)
{
    CStringW _szResult;

    _szResult += L'{';

    for (DWORD i = 0; i != _cbData; ++i)
    {
        if ((i % 8) == 0)
        {
            _szResult += L'\r';
            _szResult += L'\n';
            _szResult += L' ';
            _szResult += L' ';
            _szResult += L' ';
            _szResult += L' ';
        }
        _szResult.AppendFormat(L"0x%.2X, ", _pData[i]);
    }

    _szResult += L'\r';
    _szResult += L'\n';
    _szResult += L'}';

    return _szResult;
}


namespace bcrypt
{
    TEST_CLASS(BCryptGenRandom)
    {
        AwaysNullGuard Guard;

    public:
        BCryptGenRandom()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenRandom;
        }

        TEST_METHOD(BCRYPT_USE_SYSTEM_PREFERRED_RNG模式)
        {
            // Windows XP
            {
                UCHAR _Temp[15] = {};
                long _Status = ::BCryptGenRandom(nullptr, _Temp, sizeof(_Temp), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
                Assert::IsTrue(_Status >= 0);

                const UCHAR _Temp2[15] = {};
                Assert::IsFalse(memcpy(_Temp, _Temp2, sizeof(_Temp2)) == 0);
            }

            // Windows Vista RTM
            {
                AutoRecoveryGuard<bool> _Guard0(YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider, false);
                AutoRecoveryGuard<bool> _Guard1(YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider, false);
                AutoRecoveryGuard<bool> _Guard2(YY::Thunks::aways_null_try_get_BCryptGenRandom, false);
                AutoRecoveryGuard<uint64_t> _SustemVersionGuard(g_uSystemVersion, __WindowsNT6_SP1);

                UCHAR _Temp[15] = {};
                long _Status = ::BCryptGenRandom(nullptr, _Temp, sizeof(_Temp), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
                Assert::IsTrue(_Status >= 0);
                const UCHAR _Temp2[15] = {};
                Assert::IsFalse(memcpy(_Temp, _Temp2, sizeof(_Temp2)) == 0);
            }
        }

        TEST_METHOD(BCryptOpen在关闭)
        {
            BCRYPT_ALG_HANDLE _hAlg = nullptr;
            auto _Status = ::BCryptOpenAlgorithmProvider(&_hAlg, BCRYPT_RNG_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hAlg);

            UCHAR _Temp[15] = {};
            _Status = ::BCryptGenRandom(_hAlg, _Temp, sizeof(_Temp), 0);
            Assert::IsTrue(_Status >= 0);

            const UCHAR _Temp2[15] = {};
            Assert::IsFalse(memcpy(_Temp, _Temp2, sizeof(_Temp2)) == 0);

            _Status = ::BCryptCloseAlgorithmProvider(_hAlg, 0);
            Assert::IsTrue(_Status >= 0);
        }
    };

    TEST_CLASS(BCryptHash)
    {
        AwaysNullGuard Guard;
    public:
        BCryptHash()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenRandom;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCreateHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptHashData;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinishHash;
        }

        template<size_t kTargetShaLength>
        static void TestHash(_In_z_ LPCWSTR _szAlgId, _In_ ULONG _fFlags, _In_ const byte (&_pTargetSha)[kTargetShaLength], const char* _szKey = nullptr)
        {
            BCRYPT_ALG_HANDLE _hAlg = nullptr;
            int _Status = ::BCryptOpenAlgorithmProvider(&_hAlg, _szAlgId, nullptr, _fFlags);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hAlg);
            BCRYPT_HASH_HANDLE _hHash = nullptr;
            _Status = ::BCryptCreateHash(_hAlg, &_hHash, nullptr, 0, (PUCHAR)_szKey, _szKey ? (ULONG)strlen(_szKey) : 0, 0);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hHash);

            _Status = ::BCryptHashData(_hHash, (PUCHAR)"123", 3, 0);
            Assert::IsTrue(_Status >= 0);

            byte _ShaCurrent[kTargetShaLength] = {};
            _Status = ::BCryptFinishHash(_hHash, _ShaCurrent, sizeof(_ShaCurrent), 0);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(_ShaCurrent), ToHexString(_pTargetSha));

            _Status = ::BCryptDestroyHash(_hHash);
            Assert::IsTrue(_Status >= 0);
            _Status = ::BCryptCloseAlgorithmProvider(_hAlg, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(MD5)
        {
            static const byte kTargetSha[16] = { 0x20, 0x2c, 0xb9, 0x62, 0xac, 0x59, 0x07, 0x5b, 0x96, 0x4b, 0x07, 0x15, 0x2d, 0x23, 0x4b, 0x70 };

            TestHash(BCRYPT_MD5_ALGORITHM, 0, kTargetSha);
        }

        TEST_METHOD(Sha1)
        {
            static const byte kTargetSha[20] = { 0x40, 0xbd, 0x00, 0x15, 0x63, 0x08, 0x5f, 0xc3, 0x51, 0x65, 0x32, 0x9e, 0xa1, 0xff, 0x5c, 0x5e, 0xcb, 0xdb, 0xbe, 0xef };

            TestHash(BCRYPT_SHA1_ALGORITHM, 0, kTargetSha);
        }

        TEST_METHOD(Sha256)
        {
            static const byte kTargetSha[32] = { 0xa6, 0x65, 0xa4, 0x59, 0x20, 0x42, 0x2f, 0x9d, 0x41, 0x7e, 0x48, 0x67, 0xef, 0xdc, 0x4f, 0xb8, 0xa0, 0x4a, 0x1f, 0x3f, 0xff, 0x1f, 0xa0, 0x7e, 0x99, 0x8e, 0x86, 0xf7, 0xf7, 0xa2, 0x7a, 0xe3 };

            TestHash(BCRYPT_SHA256_ALGORITHM, 0, kTargetSha);
        }

        TEST_METHOD(HMAC_Sha1)
        {
            struct TestInfo
            {
                const char* pKey;
                byte TargetSha1[20];
            };

            static const TestInfo s_Info[] =
            {
                {"", { 0x65, 0x8a, 0x09, 0x01, 0x62, 0x35, 0x68, 0xea, 0x5c, 0x36, 0x31, 0xcf, 0x61, 0x93, 0xa0, 0x23, 0xd6, 0x57, 0xae, 0x4f }},
                {"1", { 0x9e, 0x72, 0xd6, 0x6a, 0x7e, 0xe6, 0xf0, 0x1a, 0xbd, 0x7e, 0xd7, 0x6c, 0xcf, 0x94, 0xfb, 0x3e, 0x70, 0xf4, 0x0e, 0x45 }},
                {"456", { 0xc9, 0x4a, 0x24, 0x9b, 0x57, 0xc0, 0x62, 0xba, 0x17, 0x5d, 0xb6, 0x43, 0x41, 0x24, 0x22, 0xe8, 0xc3, 0x91, 0x63, 0x54 }},
            };

            for (auto& _Item : s_Info)
            {
                TestHash(BCRYPT_SHA1_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG, _Item.TargetSha1, _Item.pKey);
            }
        }
    };

    TEST_CLASS(BCryptDeriveKey)
    {
        AwaysNullGuard Guard;
    public:
        BCryptDeriveKey()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptDeriveKeyPBKDF2;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDeriveKeyCapi;
        }

        TEST_METHOD(PBKDF2)
        {
            {
                BCRYPT_ALG_HANDLE hAlgorithm = NULL;
                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_SHA1_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
                Assert::IsTrue(_Status >= 0);

                UCHAR _DerivedKey[20] = {};
                _Status = ::BCryptDeriveKeyPBKDF2(hAlgorithm, (PUCHAR)"123", 3, (PUCHAR)"123456789", 9, 4, _DerivedKey, sizeof(_DerivedKey), 0);
                Assert::IsTrue(_Status >= 0);

                static const UCHAR kTargetDerivedKey[] = { 0x04, 0x11, 0xaf, 0x2e, 0x9e, 0x1e, 0xfd, 0x17, 0x7c, 0xc2, 0x06, 0x6a, 0xa0, 0x74, 0xf5, 0x79, 0x44, 0x32, 0x8b, 0x3f };
                Assert::AreEqual(ToHexString(_DerivedKey), ToHexString(kTargetDerivedKey));

            }

            {
                BCRYPT_ALG_HANDLE hAlgorithm = NULL;
                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_SHA1_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
                Assert::IsTrue(_Status >= 0);

                UCHAR _DerivedKey[30] = {};
                _Status = ::BCryptDeriveKeyPBKDF2(hAlgorithm, (PUCHAR)"123", 3, (PUCHAR)"123456789", 9, 4, _DerivedKey, sizeof(_DerivedKey), 0);
                Assert::IsTrue(_Status >= 0);

                static const UCHAR kTargetDerivedKey[] = { 0x04, 0x11, 0xaf, 0x2e, 0x9e, 0x1e, 0xfd, 0x17, 0x7c, 0xc2, 0x06, 0x6a, 0xa0, 0x74, 0xf5, 0x79, 0x44, 0x32, 0x8b, 0x3f, 0x3e, 0xe7, 0x6a, 0xbd, 0x09, 0x02, 0xd0, 0xed, 0x9c, 0xa0 };
                Assert::AreEqual(ToHexString(_DerivedKey), ToHexString(kTargetDerivedKey));
            }
        }

        TEST_METHOD(Capi)
        {
            {
                BCRYPT_ALG_HANDLE hAlgorithm = NULL;
                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0);
                Assert::IsTrue(_Status >= 0);

                BCRYPT_HASH_HANDLE _hHash = nullptr;
                _Status = ::BCryptCreateHash(hAlgorithm, &_hHash, nullptr, 0, nullptr, 0, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::IsNotNull(_hHash);

                _Status = ::BCryptHashData(_hHash, (PUCHAR)"123", 3, 0);
                Assert::IsTrue(_Status >= 0);

                UCHAR _DerivedKey[20] = {};
                _Status = ::BCryptDeriveKeyCapi(_hHash, nullptr, _DerivedKey, sizeof(_DerivedKey), 0);
                Assert::IsTrue(_Status >= 0);

                static const UCHAR kTargetDerivedKey[] = { 0x40, 0xbd, 0x00, 0x15, 0x63, 0x08, 0x5f, 0xc3, 0x51, 0x65, 0x32, 0x9e, 0xa1, 0xff, 0x5c, 0x5e, 0xcb, 0xdb, 0xbe, 0xef };
                Assert::AreEqual(ToHexString(_DerivedKey), ToHexString(kTargetDerivedKey));
            }

            {
                BCRYPT_ALG_HANDLE hAlgorithm = NULL;
                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0);
                Assert::IsTrue(_Status >= 0);

                BCRYPT_HASH_HANDLE _hHash = nullptr;
                _Status = ::BCryptCreateHash(hAlgorithm, &_hHash, nullptr, 0, nullptr, 0, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::IsNotNull(_hHash);

                _Status = ::BCryptHashData(_hHash, (PUCHAR)"123", 3, 0);
                Assert::IsTrue(_Status >= 0);

                UCHAR _DerivedKey[22] = {};
                _Status = ::BCryptDeriveKeyCapi(_hHash, nullptr, _DerivedKey, sizeof(_DerivedKey), 0);
                Assert::IsTrue(_Status >= 0);

                static const UCHAR kTargetDerivedKey[22] = { 0xaa, 0x9f, 0x40, 0x19, 0x05, 0xa0, 0x89, 0x0a, 0x1d, 0xdc, 0xe2, 0xcf, 0x2c, 0x7d, 0x98, 0x58, 0x95, 0x50, 0xeb, 0xbd, 0x3d, 0x0a };
                Assert::AreEqual(ToHexString(_DerivedKey), ToHexString(kTargetDerivedKey));
            }
        }
    };

    TEST_CLASS(BCryptGetProperty)
    {
        AwaysNullGuard Guard;
    public:
        BCryptGetProperty()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptGetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;

            Guard |= YY::Thunks::aways_null_try_get_BCryptGenRandom;

            Guard |= YY::Thunks::aways_null_try_get_BCryptCreateHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptHashData;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinishHash;

            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
        }

        TEST_METHOD(Random)
        {
            DWORD _cbGetPropertyResult;

            BCRYPT_ALG_HANDLE _hAlg = nullptr;
            int _Status = ::BCryptOpenAlgorithmProvider(&_hAlg, BCRYPT_RNG_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hAlg);

            {
                wchar_t _szAlgorithmName[256] = {};
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_ALGORITHM_NAME, (PUCHAR)_szAlgorithmName, sizeof(_szAlgorithmName), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(BCRYPT_RNG_ALGORITHM));
                Assert::AreEqual(std::wstring(_szAlgorithmName), std::wstring(BCRYPT_RNG_ALGORITHM));
            }

            {
                BCRYPT_ALG_HANDLE _hHandle = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_PROVIDER_HANDLE, (PUCHAR)&_hHandle, sizeof(_hHandle), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_hHandle));
                Assert::AreEqual((size_t)_hHandle, (size_t)_hAlg);
            }

            {
                DWORD _cbObjectLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&_cbObjectLength, sizeof(_cbObjectLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status < 0);
            }

            {
                DWORD _cbHashLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&_cbHashLength, sizeof(_cbHashLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status < 0);
            }

            {
                DWORD _cbBlockLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_HASH_BLOCK_LENGTH, (PUCHAR)&_cbBlockLength, sizeof(_cbBlockLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status < 0);
            }
            
            _Status = ::BCryptCloseAlgorithmProvider(_hAlg, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(Hash)
        {
            DWORD _cbGetPropertyResult;

            BCRYPT_ALG_HANDLE _hAlg = nullptr;
            int _Status = ::BCryptOpenAlgorithmProvider(&_hAlg, BCRYPT_SHA1_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hAlg);

            {
                wchar_t _szAlgorithmName[256] = {};
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_ALGORITHM_NAME, (PUCHAR)_szAlgorithmName, sizeof(_szAlgorithmName), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(BCRYPT_SHA1_ALGORITHM));
                Assert::AreEqual(std::wstring(_szAlgorithmName), std::wstring(BCRYPT_SHA1_ALGORITHM));
            }

            {
                DWORD _cbObjectLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&_cbObjectLength, sizeof(_cbObjectLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_cbObjectLength));
                Assert::AreNotEqual(_cbObjectLength, 0ul);
            }

            {
                DWORD _cbHashLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&_cbHashLength, sizeof(_cbHashLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_cbHashLength));
                Assert::AreEqual(_cbHashLength, 20ul);
            }

            {
                BCRYPT_ALG_HANDLE _hHandle = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_PROVIDER_HANDLE, (PUCHAR)&_hHandle, sizeof(_hHandle), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_hHandle));
                Assert::AreEqual((size_t)_hHandle, (size_t)_hAlg);
            }

            {
                DWORD _cbBlockLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hAlg, BCRYPT_HASH_BLOCK_LENGTH, (PUCHAR)&_cbBlockLength, sizeof(_cbBlockLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_cbBlockLength));
                Assert::AreEqual(_cbBlockLength, 64ul);
            }

            BCRYPT_HASH_HANDLE _hHash = nullptr;
            _Status = ::BCryptCreateHash(_hAlg, &_hHash, nullptr, 0, nullptr, 0, 0);
            Assert::IsTrue(_Status >= 0);
            Assert::IsNotNull(_hHash);

            {
                wchar_t _szAlgorithmName[256] = {};
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hHash, BCRYPT_ALGORITHM_NAME, (PUCHAR)_szAlgorithmName, sizeof(_szAlgorithmName), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(BCRYPT_SHA1_ALGORITHM));
                Assert::AreEqual(std::wstring(_szAlgorithmName), std::wstring(BCRYPT_SHA1_ALGORITHM));
            }

            {
                DWORD _cbObjectLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hHash, BCRYPT_OBJECT_LENGTH, (PUCHAR)&_cbObjectLength, sizeof(_cbObjectLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status < 0);
            }

            {
                DWORD _cbHashLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hHash, BCRYPT_HASH_LENGTH, (PUCHAR)&_cbHashLength, sizeof(_cbHashLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_cbHashLength));
                Assert::AreEqual(_cbHashLength, 20ul);
            }

            {
                BCRYPT_ALG_HANDLE _hHandle = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hHash, BCRYPT_PROVIDER_HANDLE, (PUCHAR)&_hHandle, sizeof(_hHandle), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status >= 0);
                Assert::AreEqual(size_t(_cbGetPropertyResult), sizeof(_hHandle));
                Assert::AreEqual((size_t)_hHandle, (size_t)_hAlg);
            }

            {
                DWORD _cbBlockLength = 0;
                _cbGetPropertyResult = 0;
                _Status = ::BCryptGetProperty(_hHash, BCRYPT_HASH_BLOCK_LENGTH, (PUCHAR)&_cbBlockLength, sizeof(_cbBlockLength), &_cbGetPropertyResult, 0);
                Assert::IsTrue(_Status < 0);
            }
            _Status = ::BCryptDestroyHash(_hHash);
            Assert::IsTrue(_Status >= 0);
            _Status = ::BCryptCloseAlgorithmProvider(_hAlg, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(AES加密算法相关属性)
        {
            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            {
                wchar_t _szModeBuffer[256] = {};
                DWORD _cbMode = sizeof(_szModeBuffer);
                _Status = ::BCryptGetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)_szModeBuffer, sizeof(_szModeBuffer), &_cbMode, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(BCRYPT_CHAIN_MODE_CBC, _szModeBuffer);
            }

            static constexpr const BYTE kAES128Key[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kAES128Key,
                sizeof(kAES128Key),
                0);
            Assert::IsTrue(_Status >= 0);

            {
                wchar_t _szModeBuffer[256] = {};
                DWORD _cbResult = sizeof(_szModeBuffer);
                _Status = ::BCryptGetProperty(hKey, BCRYPT_CHAINING_MODE, (PBYTE)_szModeBuffer, sizeof(_szModeBuffer), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(BCRYPT_CHAIN_MODE_CBC, _szModeBuffer);
            }

            {
                DWORD _cbBlock;
                DWORD _cbResult = sizeof(_cbBlock);
                _Status = ::BCryptGetProperty(hKey, BCRYPT_BLOCK_LENGTH, (PBYTE)&_cbBlock, sizeof(_cbBlock), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(_cbBlock, DWORD(128u / 8));
            }

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }
    };

    TEST_CLASS(BCryptSetProperty)
    {
        AwaysNullGuard Guard;
    public:
        BCryptSetProperty()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptGetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptSetProperty;

            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;

            Guard |= YY::Thunks::aways_null_try_get_BCryptGenRandom;

            Guard |= YY::Thunks::aways_null_try_get_BCryptCreateHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptHashData;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinishHash;

            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
        }

        TEST_METHOD(AES加密算法相关属性)
        {
            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            {
                _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB), 0);
                Assert::IsTrue(_Status >= 0);

                wchar_t _szModeBuffer[256] = {};
                DWORD _cbMode = sizeof(_szModeBuffer);
                _Status = ::BCryptGetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)_szModeBuffer, sizeof(_szModeBuffer), &_cbMode, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(BCRYPT_CHAIN_MODE_ECB, _szModeBuffer);
            }

            static constexpr const BYTE kAES128Key[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kAES128Key,
                sizeof(kAES128Key),
                0);
            Assert::IsTrue(_Status >= 0);

            {
                wchar_t _szModeBuffer[256] = {};
                DWORD _cbResult = sizeof(_szModeBuffer);
                _Status = ::BCryptGetProperty(hKey, BCRYPT_CHAINING_MODE, (PBYTE)_szModeBuffer, sizeof(_szModeBuffer), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(BCRYPT_CHAIN_MODE_ECB, _szModeBuffer);

                _Status = ::BCryptSetProperty(hKey, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
                Assert::IsTrue(_Status >= 0);

                _Status = ::BCryptGetProperty(hKey, BCRYPT_CHAINING_MODE, (PBYTE)_szModeBuffer, sizeof(_szModeBuffer), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);

                Assert::AreEqual(BCRYPT_CHAIN_MODE_CBC, _szModeBuffer);
            }

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }
    };

    namespace
    {
        /// <summary>十六进制文本转字节数组。</summary>
        /// <param name="_szHex">十六进制文本，大小写均可，长度必须为偶数。</param>
        std::vector<BYTE> PadNoneHexToBytes(const char* _szHex)
        {
            const auto _cbHex = strlen(_szHex);
            Assert::IsTrue((_cbHex & 1) == 0);

            std::vector<BYTE> _Result(_cbHex / 2);
            for (size_t i = 0; i != _Result.size(); ++i)
            {
                BYTE _uByte = 0;
                for (size_t j = 0; j != 2; ++j)
                {
                    const auto _ch = _szHex[i * 2 + j];
                    BYTE _uDigit = 0;
                    if (_ch >= '0' && _ch <= '9')
                    {
                        _uDigit = static_cast<BYTE>(_ch - '0');
                    }
                    else if (_ch >= 'A' && _ch <= 'F')
                    {
                        _uDigit = static_cast<BYTE>(_ch - 'A' + 10);
                    }
                    else if (_ch >= 'a' && _ch <= 'f')
                    {
                        _uDigit = static_cast<BYTE>(_ch - 'a' + 10);
                    }
                    else
                    {
                        Assert::Fail(L"十六进制文本包含非法字符。");
                    }

                    _uByte = static_cast<BYTE>((_uByte << 4) | _uDigit);
                }

                _Result[i] = _uByte;
            }

            return _Result;
        }

        // 固定 1024 位 RSA 测试密钥（CNG BCRYPT_RSAFULLPRIVATE_BLOB，RSA3 布局，密钥材料为大端）。
        // 用于与预先计算的期望值比对：期望密文按 c = m^e mod n 离线算出并固化在下方，
        // 因此测试不需要调用系统 bcrypt.dll 对拍，在没有原生 CNG 的旧系统上同样可执行。
        static constexpr const char kPadNoneFixedKeyBlobHex[] =
            "525341330004000003000000800000004000000040000000010001D5CE1FBF0641836E0690ADD3F8E6563D4EB6F1398C"
            "7637007E0BB45A0E5B151B62487B9681D9289CDCBA652D83E3E8275F57604DB934760D2D8801F347AB03F30C73524AD6"
            "B6865C5E14B07E419E3ABCC9282AC8366287B28A01A5B486C401A058E1B6F4F07B66C2F16A42EAE57B8A3C3BA7911CBB"
            "69CC348AB58016B0FEEC0DE561B22A13A0EDBE821526CBE1C8C3A0C3F14AD6E9BD2468DD4F9CBBF46A4453A4B4D44D54"
            "77948D48A707ED0715640642EB207FEA9F8EB00FA27F60CECEE44BEE9DB1AADC0505C6F1FA6798EF0F2864B247A84C5B"
            "96A010CEF8CEB3B241A75FB752BA019B7886DF24AAAD216EC72870F5F34A8BCE4EB8E8F69BA58D706B4A0789D3E92D15"
            "3C467E8945525981A293C1BEDAF6C02A148793271FD62AADD3489905C7CE256512B1452F9985CEABC9F39F3B8872AFC9"
            "F7F3D1E0A3206CB7F762FF2AC5234A6FE38A948D5D07E2B6BEEDCB96D5174A9084202EC31A7FDA5FD23AD1024816C520"
            "FBEA98E6B69D0FC80E74A642BF98161525B12938C2CF5AD9D2B1532A605D07780E2FB75260E4C9CC99F079A0753AB7A6"
            "95AC507B155194C9FED5ACD563BFF0D35B951C1091A3265479626474E9AD5490162D4851E78B76A1182336845A97786F"
            "6CFAE98F92DCA8CDF9F904F6C7754904D4E173A293A84FDF772EF7C6BDCC13FDC9EAC44037FB0E54092FDBBFBF9D5440"
            "0463D80089A37B70B0433E7E8DF5DE72EDE598B941F83BFB7E279880F4A963A7FE5587CC6A2FD2174F91B3254BFFC1D3"
            "B06730E59135B07240E023A777D1E2D1C098F494EA363A31437399";

        // 固定明文 00 01 02 ... 7F 的期望密文：由上面的固定密钥按 c = m^e mod n 离线计算。
        static constexpr const char kPadNoneFixedCipherHex[] =
            "4413FDCDDD97B4625256C1D0744055F1A070C71578EB194021F282834D5882C4F588ECB457FD3D9E2E61FB8C2C0EE7C6"
            "6E039CE05EA7FA6BEB3975E1F73C2261DFE9BEA459C7A2F1E1E87699CCE4F8572557C3418A0B2B013D8470786966A0C9"
            "29D88B8DD612AE79F68076EB549BAFB309925BFEA508C71D63577EF152614BC1";

        /// <summary>固定明文 00 01 02 ... 7F；首字节为 0，保证数值必定小于 1024 位模数。</summary>
        std::vector<BYTE> PadNoneMakeFixedPlain()
        {
            std::vector<BYTE> _Plain(128);
            for (size_t i = 0; i != _Plain.size(); ++i)
            {
                _Plain[i] = static_cast<BYTE>(i);
            }

            return _Plain;
        }

        /// <summary>PAD_NONE 用例共用的 RSA 密钥对，析构时释放全部句柄。</summary>
        struct PadNoneTestKey
        {
            BCRYPT_ALG_HANDLE hAlgorithm = NULL;
            BCRYPT_KEY_HANDLE hKey = NULL;
            BCRYPT_KEY_HANDLE hPublicKey = NULL;
            std::vector<BYTE> vecPublicBlob;
            ULONG cbModulus = 0;

            ~PadNoneTestKey()
            {
                if (hPublicKey != NULL)
                {
                    ::BCryptDestroyKey(hPublicKey);
                }

                if (hKey != NULL)
                {
                    ::BCryptDestroyKey(hKey);
                }

                if (hAlgorithm != NULL)
                {
                    ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
                }
            }

            /// <summary>导出当前密钥句柄的 CNG 格式公钥 Blob，供导入公钥句柄复用。</summary>
            void ExportPublicBlob()
            {
                ULONG _cbPublicBlob = 0;
                auto _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_RSAPUBLIC_BLOB, nullptr, 0, &_cbPublicBlob, 0);
                Assert::IsTrue(_Status >= 0);

                vecPublicBlob.resize(_cbPublicBlob);
                _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_RSAPUBLIC_BLOB, vecPublicBlob.data(), (ULONG)vecPublicBlob.size(), &_cbPublicBlob, 0);
                Assert::IsTrue(_Status >= 0);
                vecPublicBlob.resize(_cbPublicBlob);
            }

            /// <summary>生成指定长度的随机密钥对。</summary>
            /// <param name="_uBitLength">密钥位数，取值 512~4096。</param>
            void Init(ULONG _uBitLength)
            {
                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
                Assert::IsTrue(_Status >= 0);

                _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hKey, _uBitLength, 0);
                Assert::IsTrue(_Status >= 0);

                _Status = ::BCryptFinalizeKeyPair(hKey, 0);
                Assert::IsTrue(_Status >= 0);

                cbModulus = _uBitLength / 8;
                ExportPublicBlob();
            }

            /// <summary>导入内置的固定 1024 位测试密钥，用于与预先计算的期望值比对。</summary>
            void InitFixed()
            {
                const auto _vecBlob = PadNoneHexToBytes(kPadNoneFixedKeyBlobHex);
                Assert::IsTrue(_vecBlob.size() >= sizeof(BCRYPT_RSAKEY_BLOB));
                const auto _pHeader = reinterpret_cast<const BCRYPT_RSAKEY_BLOB*>(_vecBlob.data());

                auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
                Assert::IsTrue(_Status >= 0);

                _Status = ::BCryptImportKeyPair(hAlgorithm, NULL, BCRYPT_RSAFULLPRIVATE_BLOB, &hKey,
                    const_cast<PUCHAR>(_vecBlob.data()), (ULONG)_vecBlob.size(), 0);
                Assert::IsTrue(_Status >= 0);

                cbModulus = _pHeader->cbModulus;
                ExportPublicBlob();
            }

            /// <summary>用已导出的公钥 Blob 导入仅含公钥的密钥句柄。</summary>
            void ImportPublic()
            {
                const auto _Status = ::BCryptImportKeyPair(hAlgorithm, NULL, BCRYPT_RSAPUBLIC_BLOB, &hPublicKey, vecPublicBlob.data(), (ULONG)vecPublicBlob.size(), 0);
                Assert::IsTrue(_Status >= 0);
            }
        };

        /// <summary>生成确定性伪随机数据；首字节固定为 0，保证数值必定小于模数。</summary>
        /// <param name="_cbData">字节数。</param>
        /// <param name="_uSeed">随机种子，同一种子必定得到同一数据。</param>
        std::vector<BYTE> PadNoneMakeInput(ULONG _cbData, UINT32 _uSeed)
        {
            std::vector<BYTE> _Data(_cbData);
            auto _uState = _uSeed * 2654435761u + 1u;
            for (auto& _Item : _Data)
            {
                _uState = _uState * 1103515245u + 12345u;
                _Item = static_cast<BYTE>(_uState >> 16);
            }

            if (!_Data.empty())
            {
                _Data[0] = 0;
            }

            return _Data;
        }

        /// <summary>用当前（fallback）实现做一次成功的完整 PAD_NONE 加密。</summary>
        /// <param name="_hKey">公钥或私钥句柄。</param>
        /// <param name="_vecInput">待加密的大端明文块。</param>
        /// <param name="_cbModulus">模长字节数，即输出长度。</param>
        /// <param name="_fFlags">填充标志，默认 BCRYPT_PAD_NONE。</param>
        std::vector<BYTE> PadNoneEncryptTo(BCRYPT_KEY_HANDLE _hKey, const std::vector<BYTE>& _vecInput, ULONG _cbModulus, ULONG _fFlags = BCRYPT_PAD_NONE)
        {
            std::vector<BYTE> _vecResult(_cbModulus);
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_hKey, const_cast<PUCHAR>(_vecInput.data()), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecResult.data(), (ULONG)_vecResult.size(), &_cbResult, _fFlags);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_cbModulus, _cbResult);
            _vecResult.resize(_cbResult);
            return _vecResult;
        }

        /// <summary>用当前（fallback）实现做一次成功的完整 PAD_NONE 解密。</summary>
        /// <param name="_hKey">必须包含私有部分的密钥句柄。</param>
        /// <param name="_vecInput">待解密的定长大端密文块。</param>
        /// <param name="_cbModulus">模长字节数，即输出长度。</param>
        /// <param name="_fFlags">填充标志，默认 BCRYPT_PAD_NONE。</param>
        std::vector<BYTE> PadNoneDecryptTo(BCRYPT_KEY_HANDLE _hKey, const std::vector<BYTE>& _vecInput, ULONG _cbModulus, ULONG _fFlags = BCRYPT_PAD_NONE)
        {
            std::vector<BYTE> _vecResult(_cbModulus);
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_hKey, const_cast<PUCHAR>(_vecInput.data()), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecResult.data(), (ULONG)_vecResult.size(), &_cbResult, _fFlags);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_cbModulus, _cbResult);
            _vecResult.resize(_cbResult);
            return _vecResult;
        }

        /// <summary>返回一次 PAD_NONE 运算的耗时（毫秒），用于性能用例记录日志。</summary>
        /// <param name="_uStart">QueryPerformanceCounter 记录的起始值。</param>
        /// <param name="_uFrequency">QueryPerformanceFrequency 记录的频率。</param>
        INT64 PadNoneElapsedMilliseconds(INT64 _uStart, INT64 _uFrequency)
        {
            LARGE_INTEGER _uNow;
            ::QueryPerformanceCounter(&_uNow);
            return (_uNow.QuadPart - _uStart) * 1000 / _uFrequency;
        }

        /// <summary>把 PAD_NONE 用例的密钥长度与耗时写进测试输出。</summary>
        /// <param name="_uBitLength">密钥位数。</param>
        /// <param name="_uLoopCount">循环次数。</param>
        /// <param name="_uElapsedMilliseconds">总耗时（毫秒）。</param>
        void PadNoneLogPerformance(ULONG _uBitLength, ULONG _uLoopCount, INT64 _uElapsedMilliseconds)
        {
            CStringW _szMessage;
            _szMessage.AppendFormat(L"%u 位 PAD_NONE 运算 %u 次，总耗时 %lld ms，平均 %lld ms。",
                _uBitLength, _uLoopCount, _uElapsedMilliseconds, _uElapsedMilliseconds / _uLoopCount);
            Logger::WriteMessage(static_cast<LPCWSTR>(_szMessage));
        }

        /// <summary>标准 base64 解码（含 = 填充、无换行）。</summary>
        /// <param name="_szBase64">base64 文本。</param>
        std::vector<BYTE> PadNoneBase64Decode(const char* _szBase64)
        {
            DWORD _cbResult = 0;
            Assert::IsTrue(::CryptStringToBinaryA(_szBase64, 0, CRYPT_STRING_BASE64, nullptr, &_cbResult, nullptr, nullptr));

            std::vector<BYTE> _Result(_cbResult);
            Assert::IsTrue(::CryptStringToBinaryA(_szBase64, 0, CRYPT_STRING_BASE64, _Result.data(), &_cbResult, nullptr, nullptr));
            _Result.resize(_cbResult);
            return _Result;
        }

        /// <summary>把 PKIX PEM 文本转成 DER 字节（丢弃 BEGIN/END 等含 "-" 的头部行与换行）。</summary>
        /// <param name="_szPem">含 BEGIN/END 行的 PEM 文本。</param>
        std::vector<BYTE> PadNoneDecodePem(const char* _szPem)
        {
            std::string _Body;
            std::string _Line;
            for (auto _p = _szPem; ; ++_p)
            {
                const auto _ch = *_p;
                if (_ch == '\r' || _ch == '\n' || _ch == 0)
                {
                    // 头部/尾部行形如 "-----BEGIN PUBLIC KEY-----"，含 "-"，不属于 base64 内容
                    if (_Line.find('-') == std::string::npos)
                    {
                        _Body += _Line;
                    }

                    _Line.clear();
                    if (_ch == 0)
                    {
                        break;
                    }
                }
                else
                {
                    _Line += _ch;
                }
            }

            return PadNoneBase64Decode(_Body.c_str());
        }

        /// <summary>用 CryptoAPI 的 AES-128-CBC 解密并去掉 PKCS#7 填充。</summary>
        /// <param name="_vecKey">16 字节 AES 密钥。</param>
        /// <param name="_vecIv">16 字节 IV。</param>
        /// <param name="_vecCipher">密文，长度必须是 16 的整数倍。</param>
        std::vector<BYTE> PadNoneAes128CbcDecrypt(const std::vector<BYTE>& _vecKey, const std::vector<BYTE>& _vecIv, const std::vector<BYTE>& _vecCipher)
        {
            Assert::AreEqual(16u, (unsigned)_vecKey.size());
            Assert::AreEqual(16u, (unsigned)_vecIv.size());

            HCRYPTPROV _hProv = NULL;
            Assert::IsTrue(::CryptAcquireContextW(&_hProv, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT));

            // PLAINTEXTKEYBLOB：BLOBHEADER + cbKeySize + 密钥字节
            struct
            {
                BLOBHEADER h;
                DWORD cbKeySize;
                BYTE rgbKeyData[16];
            } _KeyBlob = { { PLAINTEXTKEYBLOB, CUR_BLOB_VERSION, 0, CALG_AES_128 }, 16, {} };
            memcpy(_KeyBlob.rgbKeyData, _vecKey.data(), 16);

            HCRYPTKEY _hKey = NULL;
            Assert::IsTrue(::CryptImportKey(_hProv, reinterpret_cast<const BYTE*>(&_KeyBlob), sizeof(_KeyBlob), 0, 0, &_hKey));
            Assert::IsTrue(::CryptSetKeyParam(_hKey, KP_IV, _vecIv.data(), 0));

            std::vector<BYTE> _vecPlain = _vecCipher;
            DWORD _cbPlain = static_cast<DWORD>(_vecPlain.size());
            Assert::IsTrue(::CryptDecrypt(_hKey, 0, TRUE, 0, _vecPlain.data(), &_cbPlain));
            _vecPlain.resize(_cbPlain);

            ::CryptDestroyKey(_hKey);
            ::CryptReleaseContext(_hProv, 0);
            return _vecPlain;
        }

        /// <summary>从会话 JSON 中取出 "key" / "iv" 字段的 base64 值。</summary>
        /// <param name="_szSessionJson">形如 {"key":"...","iv":"..."} 的 UTF-8 文本。</param>
        /// <param name="_szName">字段名，必须是 "key" 或 "iv"。</param>
        std::vector<BYTE> PadNoneGetSessionField(const std::string& _szSessionJson, const char* _szName)
        {
            std::string _Pattern = std::string("\"") + _szName + "\":\"";
            const auto _uPos = _szSessionJson.find(_Pattern);
            Assert::IsTrue(_uPos != std::string::npos);

            const auto _uBegin = _uPos + _Pattern.size();
            const auto _uEnd = _szSessionJson.find('"', _uBegin);
            Assert::IsTrue(_uEnd != std::string::npos);

            const std::string _szValue = _szSessionJson.substr(_uBegin, _uEnd - _uBegin);
            return PadNoneBase64Decode(_szValue.c_str());
        }

        /// <summary>把 CERT_PUBLIC_KEY_INFO 导入为 CNG 公钥句柄。</summary>
        /// <param name="_szPem">PKIX PEM 公钥文本。</param>
        BCRYPT_KEY_HANDLE PadNoneImportPemPublicKey(const char* _szPem)
        {
            const auto _vecDer = PadNoneDecodePem(_szPem);

            CERT_PUBLIC_KEY_INFO* _pInfo = nullptr;
            DWORD _cbInfo = 0;
            Assert::IsTrue(::CryptDecodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, _vecDer.data(),
                static_cast<DWORD>(_vecDer.size()), CRYPT_DECODE_ALLOC_FLAG, nullptr, &_pInfo, &_cbInfo));

            BCRYPT_KEY_HANDLE _hKey = nullptr;
            const auto _bImported = ::CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, _pInfo, 0, nullptr, &_hKey);
            ::LocalFree(_pInfo);
            Assert::IsTrue(_bImported);
            Assert::IsNotNull(_hKey);
            return _hKey;
        }
    }

    TEST_CLASS(BCryptEncrypt)
    {
        AwaysNullGuard Guard;

    public:
        BCryptEncrypt()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptEncrypt;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDecrypt;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinalizeKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptSetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptImportKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_CryptImportPublicKeyInfoEx2;
        }

        TEST_METHOD(AES加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BYTE rgbIV[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
            };

            static constexpr const BYTE kAES128Key[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kAES128Key,
                sizeof(kAES128Key),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);
            Assert::AreEqual(cbCipherText, (ULONG)vecCipherText.size());

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            static const BYTE kTargetEncryptData[] =
            { 
                0xC6, 0xA1, 0x3B, 0x37, 0x87, 0x8F, 0x5B, 0x82, 
                0x6F, 0x4F, 0x81, 0x62, 0xA1, 0xC8, 0xD8, 0x79, 
                0xB1, 0xA2, 0x92, 0x73, 0xBE, 0x2C, 0x42, 0x07, 
                0xA5, 0xAC, 0xE3, 0x93, 0x39, 0x8C, 0xB6, 0xFB, 
            };

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(DES加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BYTE rgbIV[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static constexpr const BYTE kDESKey[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static const BYTE kTargetEncryptData[] =
            {
                0xA5, 0x17, 0x3A, 0xD5, 0x95, 0x7B, 0x43, 0x70,
                0x5A, 0x8C, 0xFC, 0x7E, 0xF9, 0x26, 0x6F, 0x57,
                0xD0, 0x69, 0x16, 0x84, 0x0B, 0x48, 0x4C, 0x2A,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_DES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kDESKey,
                sizeof(kDESKey),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);

            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RC2加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BYTE rgbIV[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static constexpr const BYTE kSecretKey[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static const BYTE kTargetEncryptData[] =
            {
                0xD3, 0x3B, 0x1D, 0x1C, 0x25, 0xA6, 0xED, 0x7A,
                0x4F, 0xF3, 0x01, 0xC4, 0x72, 0xB1, 0x6F, 0xA4,
                0x5A, 0xDA, 0x0B, 0xFE, 0x38, 0x33, 0x46, 0xC1,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RC2_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kSecretKey,
                sizeof(kSecretKey),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);

            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RC4加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static constexpr const BYTE kSecretKey[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static const BYTE kTargetEncryptData[] =
            {
                0xD5, 0xD1, 0xC6, 0xCE, 0xD5, 0xB3, 0xE6, 0x4D,
                0xD1, 0x50, 0xCC, 0x68, 0x39, 0x59, 0xFD, 0xDF,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RC4_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kSecretKey,
                sizeof(kSecretKey),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);

            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(_3DES加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static constexpr const BYTE kSecretKey[192/8] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static const BYTE kTargetEncryptData[] =
            {
                0xE1, 0xB2, 0x46, 0xE5, 0xA7, 0xC7, 0x4C, 0xBC,
                0x27, 0x3B, 0xF0, 0xB4, 0x0E, 0xDB, 0xF8, 0xF5,
                0xCA, 0xDD, 0xCA, 0x87, 0x87, 0x53, 0x6A, 0xD4,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_3DES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            /*{
                wchar_t _cbHashLength[100];
                DWORD _cbResult = 0;
                _Status = ::BCryptGetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PUCHAR)&_cbHashLength, sizeof(_cbHashLength), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);
            }*/

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kSecretKey,
                sizeof(kSecretKey),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);

            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }
        
        TEST_METHOD(_3DES_112加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static constexpr const BYTE kSecretKey[128/8] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
            };

            static const BYTE kTargetEncryptData[] =
            {
                0x33, 0xB2, 0xB0, 0x52, 0x19, 0x73, 0xD0, 0xAC,
                0x13, 0xF5, 0x42, 0x2E, 0x13, 0xC9, 0xE0, 0x68,
                0x04, 0x5A, 0xB4, 0x82, 0x82, 0x24, 0x6B, 0x06,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_3DES_112_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            /*{
                DWORD _cbHashLength[100];
                DWORD _cbResult = 0;
                _Status = ::BCryptGetProperty(hAlgorithm, BCRYPT_BLOCK_SIZE_LIST, (PUCHAR)&_cbHashLength, sizeof(_cbHashLength), &_cbResult, 0);
                Assert::IsTrue(_Status >= 0);
            }*/

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kSecretKey,
                sizeof(kSecretKey),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);

            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(kTargetEncryptData), ToHexString(vecCipherText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RSA加密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BCRYPT_ALG_HANDLE hAlgorithm = NULL;
            auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey = NULL;
            _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hKey, 0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                const_cast<PUCHAR>(kPlainText),
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                nullptr,
                0,
                &cbCipherText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            Assert::IsTrue(cbCipherText != 0);

            std::vector<BYTE> vecCipherText(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                const_cast<PUCHAR>(kPlainText),
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            ULONG cbPlainText = 0;
            _Status = ::BCryptDecrypt(
                hKey,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                NULL,
                nullptr,
                0,
                nullptr,
                0,
                &cbPlainText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecPlainText(cbPlainText);
            _Status = ::BCryptDecrypt(
                hKey,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                NULL,
                nullptr,
                0,
                vecPlainText.data(),
                (ULONG)vecPlainText.size(),
                &cbPlainText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            Assert::AreEqual((ULONG)sizeof(kPlainText), cbPlainText);
            vecPlainText.resize(cbPlainText);

            Assert::AreEqual(ToHexString(kPlainText), ToHexString(vecPlainText));

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(PAD_NONE尺寸探测_任意输入长度应返回模长)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(129, 1);

            for (ULONG _cbInput : { 0u, 1u, 127u, 128u, 129u })
            {
                ULONG _cbResult = 0;
                const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), _cbInput, nullptr, nullptr, 0,
                    nullptr, 0, &_cbResult, BCRYPT_PAD_NONE);
                Assert::AreEqual(STATUS_SUCCESS, _Status);
                Assert::AreEqual(_Key.cbModulus, _cbResult);
            }
        }

        TEST_METHOD(PAD_NONE加密_输入长度小于模长应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 2);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            for (ULONG _cbInput : { 0u, 1u, 127u })
            {
                ULONG _cbResult = 0;
                const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), _cbInput, nullptr, nullptr, 0,
                    _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
                Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);

                // CNG 在输入校验之前就已写入模长
                Assert::AreEqual(_Key.cbModulus, _cbResult);
            }
        }

        TEST_METHOD(PAD_NONE加密_输入长度大于模长应截断为前模长字节)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 3);
            auto _vecExpected = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);

            // 实测 CNG 允许 cbInput 大于模长，尾部多余字节被忽略
            _vecInput.push_back(0xFF);
            auto _vecActual = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecActual));
        }

        TEST_METHOD(PAD_NONE加密_公钥与私钥句柄结果应一致)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);
            _Key.ImportPublic();

            auto _vecInput = PadNoneMakeInput(128, 4);

            auto _vecCipherByPrivate = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);
            auto _vecCipherByPublic = PadNoneEncryptTo(_Key.hPublicKey, _vecInput, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecCipherByPrivate), ToHexString(_vecCipherByPublic));
        }

        TEST_METHOD(PAD_NONE加密_固定密钥应输出预期密文)
        {
            PadNoneTestKey _Key;
            _Key.InitFixed();

            const auto _vecPlain = PadNoneMakeFixedPlain();
            const auto _vecCipher = PadNoneEncryptTo(_Key.hKey, _vecPlain, _Key.cbModulus);

            // 期望密文由固定测试密钥按 c = m^e mod n 离线计算，直接逐字节比对
            Assert::AreEqual(std::string(kPadNoneFixedCipherHex), ToHexString(_vecCipher));
        }

        TEST_METHOD(PAD_NONE加密_输入大于等于模长应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            std::vector<BYTE> _vecInput(_Key.cbModulus, 0xFF);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE加密_输出缓冲区不足应返回BUFFER_TOO_SMALL)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 5);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 实测 CNG：输出缓冲区不足的判定早于输入长度/数值校验
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecOutput.data(), _Key.cbModulus - 1, &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_BUFFER_TOO_SMALL, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE加密_Flags为零应按裸模幂处理)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 6);
            auto _vecExpected = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);

            for (ULONG _fFlags : { ULONG(0), ULONG(BCRYPT_PAD_NONE | BCRYPT_PAD_PKCS1) })
            {
                auto _vecActual = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus, _fFlags);
                Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecActual));
            }
        }

        TEST_METHOD(PAD_NONE加密_未知Flags应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 7);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // PSS 属于签名专用，与 RSA 加解密无关
            for (ULONG _fFlags : { ULONG(BCRYPT_PAD_PSS), ULONG(0x80000000) })
            {
                ULONG _cbResult = 0xFFFFFFFF;
                const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                    _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, _fFlags);
                Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
                Assert::AreEqual(0ul, _cbResult);
            }
        }

        TEST_METHOD(PAD_NONE加密_Flags同时包含PKCS1与OAEP应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(_Key.cbModulus, 31);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 实测 CNG：PKCS1 与 OAEP 同时置位属冲突，先写模长再返回 INVALID_PARAMETER
            ULONG _cbResult = 0xFFFFFFFF;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE加密_OAEP应返回NOT_SUPPORTED)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(32, 8);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // CryptoAPI 无法表达 OAEP，此差异已在 Specs §3.2.4 记录：按原生成功路径回填模长后报告不支持
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_OAEP);
            Assert::AreEqual(STATUS_NOT_SUPPORTED, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE加密_pcbResult为空应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 9);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 故意传 pcbResult = nullptr 触发静态分析 C6387，属预期行为
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInput.data(), (ULONG)_vecInput.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), nullptr, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
        }

        TEST_METHOD(PAD_NONE加密_输入输出重叠应正确)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecInput = PadNoneMakeInput(128, 11);
            auto _vecExpected = PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);

            auto _vecInPlace = _vecInput;
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, _vecInPlace.data(), (ULONG)_vecInPlace.size(), nullptr, nullptr, 0,
                _vecInPlace.data(), (ULONG)_vecInPlace.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);

            Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecInPlace));
        }

        TEST_METHOD(PAD_NONE加密_空输入指针应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hKey, nullptr, 0, nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE加密_2048位公钥性能应满足宽松上限)
        {
            PadNoneTestKey _Key;
            _Key.Init(2048);

            auto _vecInput = PadNoneMakeInput(_Key.cbModulus, 12);
            constexpr ULONG kLoopCount = 100;

            LARGE_INTEGER _uFrequency;
            LARGE_INTEGER _uStart;
            ::QueryPerformanceFrequency(&_uFrequency);
            ::QueryPerformanceCounter(&_uStart);

            for (ULONG i = 0; i != kLoopCount; ++i)
            {
                PadNoneEncryptTo(_Key.hKey, _vecInput, _Key.cbModulus);
            }

            const auto _uElapsed = PadNoneElapsedMilliseconds(_uStart.QuadPart, _uFrequency.QuadPart);
            PadNoneLogPerformance(2048, kLoopCount, _uElapsed);

#ifdef _DEBUG
            constexpr INT64 kBudgetMilliseconds = 500;
#else
            constexpr INT64 kBudgetMilliseconds = 200;
#endif
            // 单测仅作宽松兜底，避免 CI 抖动误报；真实性能数据见日志
            Assert::IsTrue(_uElapsed <= kBudgetMilliseconds * kLoopCount);
        }

        TEST_METHOD(文档向量_响应信封应能还原Response)
        {
            static constexpr const char kPublicKeyPem[] =
                "-----BEGIN PUBLIC KEY-----\n"
                "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAoOwE1c16Is3Ydz9YcsFo\n"
                "47HPJCI6XBndpLV4dIKJ6Jq27SJZMXaoS+KMTtQhc7j4WdWBnBmx2O08T2cxNMBn\n"
                "hFJe0aEnCP8bwa3DSsv+zpaB5VFJkAWId3zubCUZrJThfyoaa6ARUytn0t789Y8S\n"
                "J2dAOMxVWLa/pEZzphcBf8Jbef5Fmnnq/5e25Jds2RylyVwLJXT5fEPJTZGpl0h5\n"
                "n10Sh9bfm4f08+qeODisdBf0Rz8wtYWfAheZGnk4sjr575VqDuu/hpULmwjJojBV\n"
                "pGSMNHxviH4qfVBLUd5yrvMAVngG705bFWqOtwzByj0KtsFnt9SMyaovzcYT2zRm\n"
                "gwIDAQAB\n"
                "-----END PUBLIC KEY-----\n";

            static constexpr const char kTStrBase64[] = "dnM3dK7ea3CYttOphchLg9G7nC74jIRbvmTNL1koqU78FxpW9qP+do9YWgHJhUE7ER1yppR/xr7lw8d6M0pQ92VgHuyU/vzJ518dkNYVa/wFb27iRJje8ELGWPpb3+c3/NTIu7xMgvKpaxkJx6OE+knFPTJRYp1uo9diMxGF5fkHAyTdeaJe7PuapoDwNSoeWAyYkAw5OZJTHiniyFgfuk3ienXL+0hTPSkwyZUGnZ0qa8iyojg6wIW+OT4JDvV56+ofAWcVOdC5tnVUxY4SBpO3vgI3ywHdn25Bb4Vavqc6nSgOdfjfRIaXldH7LaqWQttm5tzGf3OF8amVX7a0/A==";
            static constexpr const char kDataBase64[] = "qiRlZYkrYRBJyuNiu0wrbQl0KXbTxHb4d2h4FJwkFiJRZyHnu+msCo13/bMRluQsjihPBeVjUI/1WkWKPq0/yY/KPUV/9uaHIMZwAmBBxgKjPR/8iqpYI00jHi/W9Hj7D7J04wckm8HmmWYer/0Lnq3hSZRz78oYLx2go2bTie3P3s5ZiIbnEyfO7noxAQVQ";
            static constexpr const char kExpectedResponse[] =
                "{\"code\":0,\"config_version\":\"1\",\"degraded\":false,\"params\":{\"ad_popup\":{\"enable\":true}},\"ttl\":300,\"valid_until\":1765950300,\"vids\":[1001001]}";

            const auto _vecTStr = PadNoneBase64Decode(kTStrBase64);
            Assert::AreEqual(256u, (unsigned)_vecTStr.size());

            const auto _hPublicKey = PadNoneImportPemPublicKey(kPublicKeyPem);

            // 协议要求：用公钥做裸模幂（PKCS#1 v1.5 type-1 填充由本层手工去除）
            std::vector<BYTE> _vecEncodedMessage(256);
            ULONG _cbResult = 0;
            auto _Status = ::BCryptEncrypt(_hPublicKey, const_cast<PUCHAR>(_vecTStr.data()), (ULONG)_vecTStr.size(), nullptr, nullptr, 0,
                _vecEncodedMessage.data(), (ULONG)_vecEncodedMessage.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(256ul, _cbResult);
            Assert::IsTrue(::BCryptDestroyKey(_hPublicKey) >= 0);

            // type-1 填充：00 01 FF .. FF 00 <payload>
            Assert::AreEqual(BYTE(0x00), _vecEncodedMessage[0]);
            Assert::AreEqual(BYTE(0x01), _vecEncodedMessage[1]);
            size_t _uSeparator = 2;
            while (_uSeparator < _vecEncodedMessage.size() && _vecEncodedMessage[_uSeparator] == 0xFF)
            {
                ++_uSeparator;
            }
            Assert::IsTrue(_uSeparator >= 10);
            Assert::IsTrue(_uSeparator < _vecEncodedMessage.size());
            Assert::AreEqual(BYTE(0x00), _vecEncodedMessage[_uSeparator]);

            const std::string _szSessionJson(_vecEncodedMessage.data() + _uSeparator + 1, _vecEncodedMessage.data() + _vecEncodedMessage.size());
            Logger::WriteMessage(L"响应信封已按 PKCS#1 v1.5 type-1 填充还原出会话密钥 JSON。");

            const auto _vecKey = PadNoneGetSessionField(_szSessionJson, "key");
            const auto _vecIv = PadNoneGetSessionField(_szSessionJson, "iv");

            const auto _vecPlain = PadNoneAes128CbcDecrypt(_vecKey, _vecIv, PadNoneBase64Decode(kDataBase64));
            const std::string _szPlain(reinterpret_cast<const char*>(_vecPlain.data()), _vecPlain.size());

            Assert::AreEqual(std::string(kExpectedResponse), _szPlain);
        }
    };

    TEST_CLASS(BCryptDecrypt)
    {
        AwaysNullGuard Guard;

    public:
        BCryptDecrypt()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDecrypt;
            Guard |= YY::Thunks::aways_null_try_get_BCryptEncrypt;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinalizeKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptSetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptImportKeyPair;
        }

        TEST_METHOD(AES解密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BYTE rgbIV[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
            };

            static constexpr const BYTE kAES128Key[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static const BYTE kEncryptData[] =
            {
                0xC6, 0xA1, 0x3B, 0x37, 0x87, 0x8F, 0x5B, 0x82,
                0x6F, 0x4F, 0x81, 0x62, 0xA1, 0xC8, 0xD8, 0x79,
                0xB1, 0xA2, 0x92, 0x73, 0xBE, 0x2C, 0x42, 0x07,
                0xA5, 0xAC, 0xE3, 0x93, 0x39, 0x8C, 0xB6, 0xFB,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kAES128Key,
                sizeof(kAES128Key),
                0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbPlainText = 0;
            _Status = ::BCryptDecrypt(
                hKey,
                (PUCHAR)kEncryptData,
                sizeof(kEncryptData),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                NULL,
                0,
                &cbPlainText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecPlainText;
            vecPlainText.resize(cbPlainText);
            _Status = ::BCryptDecrypt(
                hKey,
                (PUCHAR)kEncryptData,
                sizeof(kEncryptData),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                vecPlainText.data(),
                (ULONG)vecPlainText.size(),
                &cbPlainText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);
            vecPlainText.resize(cbPlainText);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(cbPlainText, (ULONG)sizeof(kPlainText));

            Assert::AreEqual(ToHexString(kPlainText), ToHexString(vecPlainText));

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RSA解密测试)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
                0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
            };

            BCRYPT_ALG_HANDLE hAlgorithm = NULL;
            auto _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey = NULL;
            _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hKey, 0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                const_cast<PUCHAR>(kPlainText),
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                nullptr,
                0,
                &cbCipherText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                const_cast<PUCHAR>(kPlainText),
                sizeof(kPlainText),
                NULL,
                nullptr,
                0,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            vecCipherText.resize(cbCipherText);

            ULONG cbPlainText = 0;
            _Status = ::BCryptDecrypt(
                hKey,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                NULL,
                nullptr,
                0,
                nullptr,
                0,
                &cbPlainText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecPlainText(cbPlainText);
            _Status = ::BCryptDecrypt(
                hKey,
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                NULL,
                nullptr,
                0,
                vecPlainText.data(),
                (ULONG)vecPlainText.size(),
                &cbPlainText,
                BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            vecPlainText.resize(cbPlainText);
            Assert::AreEqual((ULONG)sizeof(kPlainText), cbPlainText);

            Assert::AreEqual(ToHexString(kPlainText), ToHexString(vecPlainText));

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(PAD_NONE解密_往返应还原明文)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecPlain = PadNoneMakeInput(_Key.cbModulus, 21);
            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, _vecPlain, _Key.cbModulus);
            auto _vecResult = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecPlain), ToHexString(_vecResult));
        }

        TEST_METHOD(PAD_NONE解密_固定密钥应输出预期明文)
        {
            PadNoneTestKey _Key;
            _Key.InitFixed();

            const auto _vecCipher = PadNoneHexToBytes(kPadNoneFixedCipherHex);
            const auto _vecPlain = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            // 期望明文对应固定测试密钥按 m = c^d mod n 离线计算的结果
            Assert::AreEqual(ToHexString(PadNoneMakeFixedPlain()), ToHexString(_vecPlain));
        }

        TEST_METHOD(PAD_NONE解密_公钥句柄应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);
            _Key.ImportPublic();

            auto _vecCipher = PadNoneEncryptTo(_Key.hPublicKey, PadNoneMakeInput(_Key.cbModulus, 22), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_Key.hPublicKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);

            // 输入校验已通过，CNG 此时已写入模长
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_输入长度小于模长应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 23), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            for (ULONG _cbInput : { 0u, 1u, 127u })
            {
                ULONG _cbResult = 0xFFFFFFFF;
                const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), _cbInput, nullptr, nullptr, 0,
                    _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
                Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);

                // 与加密侧不同：CNG 在解密侧遇到输入校验失败时写 0
                Assert::AreEqual(0ul, _cbResult);
            }
        }

        TEST_METHOD(PAD_NONE解密_密文大于等于模长应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            std::vector<BYTE> _vecCipher(_Key.cbModulus, 0xFF);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_密文大于模长应截断为前模长字节)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 24), _Key.cbModulus);
            auto _vecExpected = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            // 与加密侧一致：尾部多余字节被忽略
            _vecCipher.push_back(0x5A);
            auto _vecActual = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecActual));
        }

        TEST_METHOD(PAD_NONE解密_输出缓冲区不足应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 25), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 实测 CNG：解密侧输出缓冲区不足返回 INVALID_PARAMETER，而不是 BUFFER_TOO_SMALL
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                _vecOutput.data(), _Key.cbModulus - 1, &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_pcbResult为空应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 26), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 故意传 pcbResult = nullptr 触发静态分析 C6387，属预期行为
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), nullptr, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
        }

        TEST_METHOD(PAD_NONE解密_输出为空应返回模长)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 33), _Key.cbModulus);

            // 实测 CNG：pOutput 为空时只做尺寸探测，返回模长
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                nullptr, 0, &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_输入输出重叠应正确)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 27), _Key.cbModulus);
            auto _vecExpected = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            auto _vecInPlace = _vecCipher;
            ULONG _cbResult = 0;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecInPlace.data(), (ULONG)_vecInPlace.size(), nullptr, nullptr, 0,
                _vecInPlace.data(), (ULONG)_vecInPlace.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);

            Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecInPlace));
        }

        TEST_METHOD(PAD_NONE解密_Flags为零应按裸模幂处理)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 28), _Key.cbModulus);
            auto _vecExpected = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            for (ULONG _fFlags : { ULONG(0), ULONG(BCRYPT_PAD_NONE | BCRYPT_PAD_OAEP) })
            {
                auto _vecActual = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus, _fFlags);
                Assert::AreEqual(ToHexString(_vecExpected), ToHexString(_vecActual));
            }
        }

        TEST_METHOD(PAD_NONE解密_未知Flags应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 29), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            for (ULONG _fFlags : { ULONG(BCRYPT_PAD_PSS), ULONG(0x80000000) })
            {
                ULONG _cbResult = 0xFFFFFFFF;
                const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                    _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, _fFlags);
                Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
                Assert::AreEqual(0ul, _cbResult);
            }
        }

        TEST_METHOD(PAD_NONE解密_Flags同时包含PKCS1与OAEP应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 32), _Key.cbModulus);
            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            // 实测 CNG：解密侧先写 0 再返回 INVALID_PARAMETER
            ULONG _cbResult = 0xFFFFFFFF;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, _vecCipher.data(), (ULONG)_vecCipher.size(), nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_PKCS1 | BCRYPT_PAD_OAEP);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(0ul, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_空输入指针应返回INVALID_PARAMETER)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            std::vector<BYTE> _vecOutput(_Key.cbModulus);

            ULONG _cbResult = 0xFFFFFFFF;
            const auto _Status = ::BCryptDecrypt(_Key.hKey, nullptr, 0, nullptr, nullptr, 0,
                _vecOutput.data(), (ULONG)_vecOutput.size(), &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_INVALID_PARAMETER, _Status);
            Assert::AreEqual(0ul, _cbResult);
        }

        TEST_METHOD(PAD_NONE解密_512位密钥应正确往返)
        {
            PadNoneTestKey _Key;
            _Key.Init(512);

            auto _vecPlain = PadNoneMakeInput(_Key.cbModulus, 31);
            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, _vecPlain, _Key.cbModulus);
            auto _vecResult = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecPlain), ToHexString(_vecResult));
        }

        TEST_METHOD(PAD_NONE解密_4096位密钥应正确往返)
        {
            PadNoneTestKey _Key;
            _Key.Init(4096);

            auto _vecPlain = PadNoneMakeInput(_Key.cbModulus, 32);
            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, _vecPlain, _Key.cbModulus);
            auto _vecResult = PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);

            Assert::AreEqual(ToHexString(_vecPlain), ToHexString(_vecResult));
        }

        TEST_METHOD(PAD_NONE解密_2048位私钥性能应满足宽松上限)
        {
            PadNoneTestKey _Key;
            _Key.Init(2048);

            auto _vecCipher = PadNoneEncryptTo(_Key.hKey, PadNoneMakeInput(_Key.cbModulus, 33), _Key.cbModulus);
            constexpr ULONG kLoopCount = 20;

            LARGE_INTEGER _uFrequency;
            LARGE_INTEGER _uStart;
            ::QueryPerformanceFrequency(&_uFrequency);
            ::QueryPerformanceCounter(&_uStart);

            for (ULONG i = 0; i != kLoopCount; ++i)
            {
                PadNoneDecryptTo(_Key.hKey, _vecCipher, _Key.cbModulus);
            }

            const auto _uElapsed = PadNoneElapsedMilliseconds(_uStart.QuadPart, _uFrequency.QuadPart);
            PadNoneLogPerformance(2048, kLoopCount, _uElapsed);

#ifdef _DEBUG
            constexpr INT64 kBudgetMilliseconds = 3000;
#else
            constexpr INT64 kBudgetMilliseconds = 1000;
#endif
            // 单测仅作宽松兜底，避免 CI 抖动误报；真实性能数据见日志
            Assert::IsTrue(_uElapsed <= kBudgetMilliseconds * kLoopCount);
        }
    };

    TEST_CLASS(BCryptExportKey)
    {
        AwaysNullGuard Guard;

    public:
        BCryptExportKey()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinalizeKeyPair;
       }

        TEST_METHOD(AES密钥导出)
        {
            static constexpr const BYTE kSecret[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static constexpr const BYTE kKeyDataBlob[] =
            {
                0x4B, 0x44, 0x42, 0x4D,
                0x01, 0x00, 0x00, 0x00,
                0x10, 0x00, 0x00, 0x00,
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateSymmetricKey(
                hAlgorithm,
                &hKey,
                nullptr,
                0,
                (PBYTE)kSecret,
                sizeof(kSecret),
                0);
            Assert::IsTrue(_Status >= 0);
            
            ULONG _cbResult;
            _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_KEY_DATA_BLOB, nullptr, 0, &_cbResult, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _KeyDataBlobBuffer(_cbResult);
            _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_KEY_DATA_BLOB, _KeyDataBlobBuffer.data(), (ULONG)_KeyDataBlobBuffer.size(), &_cbResult, 0);
            Assert::IsTrue(_Status >= 0);
            _KeyDataBlobBuffer.resize(_cbResult);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(_KeyDataBlobBuffer), ToHexString(kKeyDataBlob));
        }

        TEST_METHOD(RSA密钥导出)
        {
            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hKey, 0);
            Assert::IsTrue(_Status >= 0);

            ULONG _cbResult;
            _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_RSAPRIVATE_BLOB, nullptr, 0, &_cbResult, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _KeyDataBlobBuffer(_cbResult);
            _Status = ::BCryptExportKey(hKey, NULL, BCRYPT_RSAPRIVATE_BLOB, _KeyDataBlobBuffer.data(), (ULONG)_KeyDataBlobBuffer.size(), &_cbResult, 0);
            Assert::IsTrue(_Status >= 0);
            _KeyDataBlobBuffer.resize(_cbResult);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);

            constexpr auto kPublicExp = 3;
            constexpr auto kModulus = 128;
            constexpr auto kPrime1 = 64;
            constexpr auto kPrime2 = 64;


            struct _BCRYPT_RSAPRIVATE_BLOB : public BCRYPT_RSAKEY_BLOB
            {
                BYTE PublicExponent[kPublicExp]; // Big-endian.
                BYTE Modulus[kModulus]; // Big-endian.
                BYTE Prime1[kPrime1]; // Big-endian.
                BYTE Prime2[kPrime2]; // Big-endian.
            };

            auto _pRsaKeyBlob = (_BCRYPT_RSAPRIVATE_BLOB*)_KeyDataBlobBuffer.data();
            Assert::IsTrue(_Status >= 0);
        }
    };

    TEST_CLASS(BCryptImportKey)
    {
        AwaysNullGuard Guard;

    public:
        BCryptImportKey()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptImportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateSymmetricKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptSetProperty;
            Guard |= YY::Thunks::aways_null_try_get_BCryptEncrypt;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
        }

        TEST_METHOD(AES密钥导入)
        {
            static constexpr const BYTE kPlainText[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            static constexpr const BYTE kKeyDataBlob[] =
            {
                0x4B, 0x44, 0x42, 0x4D,
                0x01, 0x00, 0x00, 0x00,
                0x10, 0x00, 0x00, 0x00,
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
            };

            BYTE rgbIV[] =
            {
                0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
            };

            // 生成的密文如果符合预期那么说明密钥导入成功。
            static const BYTE kTargetEncryptData[] =
            {
                0xC6, 0xA1, 0x3B, 0x37, 0x87, 0x8F, 0x5B, 0x82,
                0x6F, 0x4F, 0x81, 0x62, 0xA1, 0xC8, 0xD8, 0x79,
                0xB1, 0xA2, 0x92, 0x73, 0xBE, 0x2C, 0x42, 0x07,
                0xA5, 0xAC, 0xE3, 0x93, 0x39, 0x8C, 0xB6, 0xFB,
            };

            BCRYPT_ALG_HANDLE hAlgorithm;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hKey;
            _Status = ::BCryptImportKey(
                hAlgorithm,
                NULL,
                BCRYPT_KEY_DATA_BLOB,
                &hKey,
                nullptr,
                0,
                (PBYTE)kKeyDataBlob,
                sizeof(kKeyDataBlob),
                0);
            Assert::IsTrue(_Status >= 0);
            _Status = ::BCryptSetProperty(hAlgorithm, BCRYPT_CHAINING_MODE, (PBYTE)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            Assert::IsTrue(_Status >= 0);

            ULONG cbCipherText = 0;
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                NULL,
                0,
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> vecCipherText;
            vecCipherText.resize(cbCipherText);
            _Status = ::BCryptEncrypt(
                hKey,
                (PUCHAR)kPlainText,
                sizeof(kPlainText),
                NULL,
                (PUCHAR)rgbIV,
                sizeof(rgbIV),
                vecCipherText.data(),
                (ULONG)vecCipherText.size(),
                &cbCipherText,
                BCRYPT_BLOCK_PADDING);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptDestroyKey(hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);

            Assert::AreEqual(ToHexString(vecCipherText), ToHexString(kTargetEncryptData));
        }
    };

    TEST_CLASS(BCryptImportKeyPair)
    {
        AwaysNullGuard Guard;

    public:
        BCryptImportKeyPair()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinalizeKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptImportKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptEncrypt;
        }

        TEST_METHOD(RSA私钥导入)
        {
            BCRYPT_ALG_HANDLE hAlgorithm = NULL;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hSourceKey = NULL;
            _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hSourceKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hSourceKey, 0);
            Assert::IsTrue(_Status >= 0);

            ULONG _cbPrivateBlob = 0;
            _Status = ::BCryptExportKey(hSourceKey, NULL, BCRYPT_PRIVATE_KEY_BLOB, nullptr, 0, &_cbPrivateBlob, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _PrivateBlob(_cbPrivateBlob);
            _Status = ::BCryptExportKey(hSourceKey, NULL, BCRYPT_PRIVATE_KEY_BLOB, _PrivateBlob.data(), (ULONG)_PrivateBlob.size(), &_cbPrivateBlob, 0);
            Assert::IsTrue(_Status >= 0);
            _PrivateBlob.resize(_cbPrivateBlob);

            _Status = ::BCryptDestroyKey(hSourceKey);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hImportKey = NULL;
            _Status = ::BCryptImportKeyPair(hAlgorithm, NULL, BCRYPT_PRIVATE_KEY_BLOB, &hImportKey, _PrivateBlob.data(), (ULONG)_PrivateBlob.size(), 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hImportKey, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptDestroyKey(hImportKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RSA公钥导入)
        {
            BCRYPT_ALG_HANDLE hAlgorithm = NULL;
            long _Status = ::BCryptOpenAlgorithmProvider(&hAlgorithm, BCRYPT_RSA_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hSourceKey = NULL;
            _Status = ::BCryptGenerateKeyPair(hAlgorithm, &hSourceKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(hSourceKey, 0);
            Assert::IsTrue(_Status >= 0);

            ULONG _cbPublicBlob = 0;
            _Status = ::BCryptExportKey(hSourceKey, NULL, BCRYPT_RSAPUBLIC_BLOB, nullptr, 0, &_cbPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _PublicBlob(_cbPublicBlob);
            _Status = ::BCryptExportKey(hSourceKey, NULL, BCRYPT_RSAPUBLIC_BLOB, _PublicBlob.data(), (ULONG)_PublicBlob.size(), &_cbPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);
            _PublicBlob.resize(_cbPublicBlob);

            ULONG _cbLegacyPublicBlob = 0;
            _Status = ::BCryptExportKey(hSourceKey, NULL, LEGACY_RSAPUBLIC_BLOB, nullptr, 0, &_cbLegacyPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _LegacyPublicBlob(_cbLegacyPublicBlob);
            _Status = ::BCryptExportKey(hSourceKey, NULL, LEGACY_RSAPUBLIC_BLOB, _LegacyPublicBlob.data(), (ULONG)_LegacyPublicBlob.size(), &_cbLegacyPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);
            _LegacyPublicBlob.resize(_cbLegacyPublicBlob);

            _Status = ::BCryptDestroyKey(hSourceKey);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE hImportKey = NULL;
            _Status = ::BCryptImportKeyPair(hAlgorithm, NULL, BCRYPT_RSAPUBLIC_BLOB, &hImportKey, _PublicBlob.data(), (ULONG)_PublicBlob.size(), 0);
            Assert::IsTrue(_Status >= 0);

            ULONG _cbImportedLegacyPublicBlob = 0;
            _Status = ::BCryptExportKey(hImportKey, NULL, LEGACY_RSAPUBLIC_BLOB, nullptr, 0, &_cbImportedLegacyPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _ImportedLegacyPublicBlob(_cbImportedLegacyPublicBlob);
            _Status = ::BCryptExportKey(hImportKey, NULL, LEGACY_RSAPUBLIC_BLOB, _ImportedLegacyPublicBlob.data(), (ULONG)_ImportedLegacyPublicBlob.size(), &_cbImportedLegacyPublicBlob, 0);
            Assert::IsTrue(_Status >= 0);
            _ImportedLegacyPublicBlob.resize(_cbImportedLegacyPublicBlob);

            Assert::AreEqual(ToHexString(_LegacyPublicBlob), ToHexString(_ImportedLegacyPublicBlob));

            _Status = ::BCryptDestroyKey(hImportKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(hAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(BCryptImportKeyPair公钥位长_尺寸探测应返回模长)
        {
            PadNoneTestKey _Key;
            _Key.Init(1024);

            // 导入路径必须补齐 uBitLength，否则尺寸探测会返回 0（见 SPEC §3.2.5）
            _Key.ImportPublic();

            ULONG _cbResult = 0;
            const auto _Status = ::BCryptEncrypt(_Key.hPublicKey, nullptr, 0, nullptr, nullptr, 0,
                nullptr, 0, &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(_Key.cbModulus, _cbResult);

            const auto _vecPlain = PadNoneMakeInput(_Key.cbModulus, 41);
            const auto _vecCipher = PadNoneEncryptTo(_Key.hPublicKey, _vecPlain, _Key.cbModulus);
            Assert::AreEqual((ULONG)_vecCipher.size(), _cbResult);
        }
    };

    TEST_CLASS(BCryptSignVerifySignature)
    {
        AwaysNullGuard Guard;

    public:
        BCryptSignVerifySignature()
        {
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCloseAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptGenerateKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinalizeKeyPair;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptCreateHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptHashData;
            Guard |= YY::Thunks::aways_null_try_get_BCryptFinishHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptSignHash;
            Guard |= YY::Thunks::aways_null_try_get_BCryptVerifySignature;
        }

        void RunTest(LPCWSTR _szAlgId)
        {
            BCRYPT_ALG_HANDLE _hRsaAlgorithm = NULL;
            auto _Status = ::BCryptOpenAlgorithmProvider(&_hRsaAlgorithm, _szAlgId, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_KEY_HANDLE _hKey = NULL;
            _Status = ::BCryptGenerateKeyPair(_hRsaAlgorithm, &_hKey, 1024, 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptFinalizeKeyPair(_hKey, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_ALG_HANDLE _hHashAlgorithm = NULL;
            _Status = ::BCryptOpenAlgorithmProvider(&_hHashAlgorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_HASH_HANDLE _hHash = NULL;
            _Status = ::BCryptCreateHash(_hHashAlgorithm, &_hHash, nullptr, 0, nullptr, 0, 0);
            Assert::IsTrue(_Status >= 0);

            static const BYTE kData[] = { 0x10, 0x20, 0x30, 0x40, 0x50 };
            _Status = ::BCryptHashData(_hHash, const_cast<PUCHAR>(kData), sizeof(kData), 0);
            Assert::IsTrue(_Status >= 0);

            BYTE _HashValue[32] = {};
            _Status = ::BCryptFinishHash(_hHash, _HashValue, sizeof(_HashValue), 0);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptDestroyHash(_hHash);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(_hHashAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);

            BCRYPT_PKCS1_PADDING_INFO _PaddingInfo = {};
            _PaddingInfo.pszAlgId = BCRYPT_SHA256_ALGORITHM;

            ULONG _cbSignature = 0;
            _Status = ::BCryptSignHash(_hKey, &_PaddingInfo, _HashValue, sizeof(_HashValue), nullptr, 0, &_cbSignature, BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            Assert::IsTrue(_cbSignature != 0);

            std::vector<BYTE> _Signature(_cbSignature);
            _Status = ::BCryptSignHash(_hKey, &_PaddingInfo, _HashValue, sizeof(_HashValue), _Signature.data(), (ULONG)_Signature.size(), &_cbSignature, BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);
            _Signature.resize(_cbSignature);

            _Status = ::BCryptVerifySignature(_hKey, &_PaddingInfo, _HashValue, sizeof(_HashValue), _Signature.data(), (ULONG)_Signature.size(), BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status >= 0);

            _Signature[0] ^= 0x01;
            _Status = ::BCryptVerifySignature(_hKey, &_PaddingInfo, _HashValue, sizeof(_HashValue), _Signature.data(), (ULONG)_Signature.size(), BCRYPT_PAD_PKCS1);
            Assert::IsTrue(_Status < 0);

            _Status = ::BCryptDestroyKey(_hKey);
            Assert::IsTrue(_Status >= 0);

            _Status = ::BCryptCloseAlgorithmProvider(_hRsaAlgorithm, 0);
            Assert::IsTrue(_Status >= 0);
        }

        TEST_METHOD(RSA_PKCS1签名验签)
        {
            RunTest(BCRYPT_RSA_ALGORITHM);
            RunTest(BCRYPT_RSA_SIGN_ALGORITHM);
        }
    };

    TEST_CLASS(CryptImportPublicKeyInfoEx2)
    {
        AwaysNullGuard Guard;

    public:
        CryptImportPublicKeyInfoEx2()
        {
            Guard |= YY::Thunks::aways_null_try_get_CryptImportPublicKeyInfoEx2;
            Guard |= YY::Thunks::aways_null_try_get_BCryptOpenAlgorithmProvider;
            Guard |= YY::Thunks::aways_null_try_get_BCryptExportKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptDestroyKey;
            Guard |= YY::Thunks::aways_null_try_get_BCryptEncrypt;
        }

        TEST_METHOD(RSA公钥导入)
        {
            HCRYPTPROV _hProv = NULL;
            if (!::CryptAcquireContextW(&_hProv, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
            {
                const auto _uLastError = GetLastError();
                if (_uLastError != NTE_PROV_TYPE_NOT_DEF || !::CryptAcquireContextW(&_hProv, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
                {
                    Assert::Fail(L"CryptAcquireContextW failed.");
                }
            }

            HCRYPTKEY _hSourceKey = NULL;
            Assert::IsTrue(::CryptGenKey(_hProv, AT_KEYEXCHANGE, CRYPT_EXPORTABLE | (1024 << 16), &_hSourceKey));

            DWORD _cbPublicBlob = 0;
            Assert::IsTrue(::CryptExportKey(_hSourceKey, 0, PUBLICKEYBLOB, 0, nullptr, &_cbPublicBlob));
            std::vector<BYTE> _SourcePublicBlob(_cbPublicBlob);
            Assert::IsTrue(::CryptExportKey(_hSourceKey, 0, PUBLICKEYBLOB, 0, _SourcePublicBlob.data(), &_cbPublicBlob));
            _SourcePublicBlob.resize(_cbPublicBlob);

            DWORD _cbPublicKeyInfo = 0;
            Assert::IsTrue(::CryptExportPublicKeyInfo(_hProv, AT_KEYEXCHANGE, X509_ASN_ENCODING, nullptr, &_cbPublicKeyInfo));

            std::vector<BYTE> _PublicKeyInfoBuffer(_cbPublicKeyInfo);
            auto _pPublicKeyInfo = reinterpret_cast<PCERT_PUBLIC_KEY_INFO>(_PublicKeyInfoBuffer.data());
            Assert::IsTrue(::CryptExportPublicKeyInfo(_hProv, AT_KEYEXCHANGE, X509_ASN_ENCODING, _pPublicKeyInfo, &_cbPublicKeyInfo));

            BCRYPT_KEY_HANDLE _hImportKey = nullptr;
            if (!::CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, _pPublicKeyInfo, 0, nullptr, &_hImportKey))
            {
                CStringW _szMessage;
                _szMessage.Format(L"CryptImportPublicKeyInfoEx2 failed. LastError=%u, OID=%S", GetLastError(), _pPublicKeyInfo->Algorithm.pszObjId ? _pPublicKeyInfo->Algorithm.pszObjId : "(null)");
                Assert::Fail(_szMessage.GetString());
            }
            Assert::IsNotNull(_hImportKey);

            ULONG _cbImportedBlob = 0;
            auto _Status = ::BCryptExportKey(_hImportKey, nullptr, LEGACY_RSAPUBLIC_BLOB, nullptr, 0, &_cbImportedBlob, 0);
            Assert::IsTrue(_Status >= 0);

            std::vector<BYTE> _ImportedPublicBlob(_cbImportedBlob);
            _Status = ::BCryptExportKey(_hImportKey, nullptr, LEGACY_RSAPUBLIC_BLOB, _ImportedPublicBlob.data(), (ULONG)_ImportedPublicBlob.size(), &_cbImportedBlob, 0);
            Assert::IsTrue(_Status >= 0);
            _ImportedPublicBlob.resize(_cbImportedBlob);

            Assert::AreEqual(ToHexString(_SourcePublicBlob), ToHexString(_ImportedPublicBlob));

            _Status = ::BCryptDestroyKey(_hImportKey);
            Assert::IsTrue(_Status >= 0);

            Assert::IsTrue(::CryptDestroyKey(_hSourceKey));
            Assert::IsTrue(::CryptReleaseContext(_hProv, 0));
        }
        TEST_METHOD(RSA公钥导入后PAD_NONE尺寸探测应返回模长)
        {
            HCRYPTPROV _hProv = NULL;
            if (!::CryptAcquireContextW(&_hProv, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
            {
                const auto _uLastError = GetLastError();
                if (_uLastError != NTE_PROV_TYPE_NOT_DEF || !::CryptAcquireContextW(&_hProv, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
                {
                    Assert::Fail(L"CryptAcquireContextW failed.");
                }
            }

            HCRYPTKEY _hSourceKey = NULL;
            Assert::IsTrue(::CryptGenKey(_hProv, AT_KEYEXCHANGE, CRYPT_EXPORTABLE | (1024 << 16), &_hSourceKey));

            DWORD _cbPublicKeyInfo = 0;
            Assert::IsTrue(::CryptExportPublicKeyInfo(_hProv, AT_KEYEXCHANGE, X509_ASN_ENCODING, nullptr, &_cbPublicKeyInfo));

            std::vector<BYTE> _PublicKeyInfoBuffer(_cbPublicKeyInfo);
            auto _pPublicKeyInfo = reinterpret_cast<PCERT_PUBLIC_KEY_INFO>(_PublicKeyInfoBuffer.data());
            Assert::IsTrue(::CryptExportPublicKeyInfo(_hProv, AT_KEYEXCHANGE, X509_ASN_ENCODING, _pPublicKeyInfo, &_cbPublicKeyInfo));

            BCRYPT_KEY_HANDLE _hImportKey = nullptr;
            Assert::IsTrue(::CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, _pPublicKeyInfo, 0, nullptr, &_hImportKey));

            // 该路径直接构造密钥对象，必须像 BCryptImportKeyPair 一样补齐位长，否则 PAD_NONE 会按 0 长度处理
            ULONG _cbResult = 0;
            auto _Status = ::BCryptEncrypt(_hImportKey, nullptr, 0, nullptr, nullptr, 0, nullptr, 0, &_cbResult, BCRYPT_PAD_NONE);
            Assert::AreEqual(STATUS_SUCCESS, _Status);
            Assert::AreEqual(ULONG(1024 / 8), _cbResult);

            _Status = ::BCryptDestroyKey(_hImportKey);
            Assert::IsTrue(_Status >= 0);

            Assert::IsTrue(::CryptDestroyKey(_hSourceKey));
            Assert::IsTrue(::CryptReleaseContext(_hProv, 0));
        }

        TEST_METHOD(参数校验)
        {
            Assert::IsFalse(::CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, nullptr, 0, nullptr, nullptr));
            Assert::AreEqual(DWORD(ERROR_INVALID_PARAMETER), GetLastError());
        }
    };
}
