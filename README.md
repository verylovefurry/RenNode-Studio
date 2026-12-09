# RenNode Studio

Windows 네이티브(C++20 + Win32 + Direct2D + DirectWrite + Media Foundation)로 제작된 **Ren'Py 8.6 비주얼 노벨 노드 에디터**입니다.  
외부 런타임·서드파티 라이브러리 의존성 없이 단일 네이티브 실행 파일로 동작합니다.

## 주요 기능
- **비주얼 노드 에디터**: 대사·선택지·변수·조건 분기·캐릭터/배경/애니메이션·오디오/비디오·메모·커스텀 코드 노드를 그래프로 구성 (노드 보기 / 분할 코드 보기 / 코드 보기 + 실시간 리사이즈 미니맵)
- **에디터 생산성 도구 (v1.0.1)**: 스크립트·노드 우클릭 메뉴 및 자유 컬러피커 색상 지정, 프로젝트 전체 통합 검색(`Ctrl+F`), DAG 흐름 기반 노드 자동 정렬(`Ctrl+Shift+L`), Shift 드래그 20% 겹침 다중 선택
- **클라우드 저장 & 실시간 멀티 협업 (v1.1.0)**: 계정 로그인 후 프로젝트를 클라우드에 자동 저장(프로젝트별 로컬 저장 On/Off), 팀원 커서·닉네임·작업자 표시(Soft Lock) 실시간 공유, 협업 설정에서 ID로 팀원 초대 → 알림(벨) 아이콘에서 수락/거절 (수락자는 무료 플랜도 협업 가능, 방장 플랜 Cloud Basic 2명 / Cloud Team 5명)
- **계정 · 닉네임 (v1.1.2 ~ v1.1.3)**: 중복 불가·20자 이하 닉네임(협업에서 사용자 ID 대신 표시)과 프로필/닉네임 · 에디터 라이선스 · 클라우드 구독(사용량) 3개 카드 계정 화면, 회원가입 시 닉네임 중복 확인(앱·웹사이트, v1.1.3). 공식 서버 주소는 `https://rennode.com`(v1.1.1)이며 `studio-config.json`의 `apiBaseUrl`로 재지정 가능
- **실시간 협업 고도화 (v1.1.2)**: 리프 단위 경로 델타로 서로 다른 GUI 에셋 동시 드래그, 같은 탭 팀원에게만 커서 표시(v1.1.3부터 속도 기반 베지어 곡선으로 부드럽게 보간), 팀원이 편집 중인 노드/GUI 요소에 팀원 색상 글로우 + "○○님이 편집 중" 라벨, **함께 보기**(공유 플레이테스트, 조작은 초대자만), 팀 패널의 **이동** / **호출**, 앱 내 컬러 피커, Pro 전용 협업 프로젝트 선택
- **실시간 스테이지 미리보기 & 플레이테스트**: 16:9 화면에서 캐릭터 드래그 배치, 타이핑/오디오/비디오 재생, 볼륨 조절 팝오버, 확대 플레이테스트 지원
- **GUI 프리셋 에디터 & 시스템 메시지 현지화**: Ren'Py 공식 GUI 이미지 기반 화면 시각 편집, 앱 언어별 Ren'Py 시스템 확인 메시지 11종 + 예/아니요 버튼 자동 현지화 및 프로젝트별 커스텀 편집
- **로컬 플러그인 확장 (`# @rennode-*`)**: 플러그인 상단 주석 지시어만으로 커스텀 노드·속성 입력칸·GUI 레이어 자동 등록 및 내장 미리보기 지원 ([플러그인 가이드라인 요약](플러그인_제작_가이드라인_요약.md) / [상세 명세](PLUGIN_GUIDELINE.md))
- **Code Doctor & 원클릭 빌드**: Ren'Py 스크립트 정적 진단·자동 수정 및 Ren'Py 8.6 SDK 연동 배포 게임 빌드
- **GitHub 자동 업데이트 감지**: 앱 실행 시 최신 GitHub 릴리스를 감지하여 **지금 업데이트 / 다음에 다시 묻기 / 이 버전 유지** 선택 창 제공

## 다운로드 및 설치
[Releases](https://github.com/verylovefurry/RenNode-Studio/releases) 페이지 또는 공식 웹사이트 [rennode.com](https://rennode.com)에서 최신 `RenNodeStudio-Setup-*.exe` 설치 파일을 내려받아 설치하세요.

- 사용법: [rennode.com/manual.html](https://rennode.com/manual.html)
- 이용약관 및 개인정보 처리방침: [rennode.com/terms.html](https://rennode.com/terms.html)
- 문의 및 연락: [support@rennode.com](mailto:support@rennode.com)

## 소스에서 빌드 (Windows / MSVC)
1. Visual Studio 2022 Build Tools (`Desktop development with C++`) 설치
2. 앱 빌드:
   ```bat
   cd rennode-native
   build.bat
   ```
3. 테스트 실행:
   ```bat
   cd rennode-native
   test.bat
   ```
4. 네이티브 설치 프로그램 빌드:
   ```bat
   설치파일_빌드.bat
   ```

## 디렉터리 구조
- `rennode-native/src/` — C++20 네이티브 스튜디오 소스 코드
- `rennode-native/installer/` — 네이티브 Direct2D 설치/제거 프로그램
- `rennode-native/tools/` — 포렌식 워터마크 분석 툴 (`RenNodeInspector`)
- `rennode-native/tests/` — 컴파일러·파서·임포터·미디·플러그인·업데이터 단위/골든 테스트
- `examples/` — 플러그인 예시 ([test_popup_plugin.rpy](examples/test_popup_plugin.rpy))
- `PLUGIN_GUIDELINE.md`, `플러그인_제작_가이드라인_요약.md` — 플러그인 제작 가이드 문서
