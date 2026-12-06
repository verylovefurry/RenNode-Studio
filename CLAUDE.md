# 렌파이 보조 (RenNode Studio) 프로젝트 지침

## 핸드오프: 개발 원칙

- **외부 오픈소스의 도움 없이 모두 직접 작성한다.** C++20 · Win32 · Direct2D · DirectWrite · WIC · Windows Media Foundation · WinHTTP · CNG(BCrypt) 등 Windows SDK와 C++ 표준 라이브러리만 사용하며, 외부 C++ 라이브러리나 외부 프로젝트 코드를 복사·차용하지 않는다. (2026-11-26 사용자 지시)
- **예외: `Yjs`(MIT)** 는 추후 실시간 멀티 협업(CRDT) 기능에 한해 사용을 허용한다. 조건은 라이선스 고지: 앱의 설정 → 오픈소스 라이선스 화면과 배포 문서 `THIRD_PARTY_LICENSES.txt`에 MIT 라이선스 전문과 저작권 표시(Copyright (c) Kevin Jahns)를 포함한다. (2026-11-26 사용자 지시)
- 저작권 보호 방침: 빌드 산출물(`.exe`, `.rpa`/`.rpak`/`.rpi`, 원본 없는 `.rpyc`)과 외부 디컴파일 도구(unrpyc 등)를 거친 소스는 임포트 단계에서 차단한다. 평문 `.rpy` 소스와 자체 프로젝트만 허용한다.
- 앱은 로컬 HTTP 서버 없이 단일 네이티브 Windows 실행 파일(`rennode-native/build/RenNodeStudio.exe`)로 동작한다.

전체 구조는 `프로젝트_구조.md`, 제품 방향은 `기획안.md`를 참고한다.
