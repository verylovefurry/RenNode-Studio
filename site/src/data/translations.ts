export type AppLang = 'ko' | 'en' | 'ja' | 'zh-Hans' | 'zh-Hant';

export const SUPPORTED_LANGS: readonly AppLang[] = [
  'ko',
  'en',
  'ja',
  'zh-Hans',
  'zh-Hant',
] as const;

export interface TranslationDict {
  htmlLang: string;
  pageTitle: string;
  pageDesc: string;
  skipToContent: string;
  navAriaLabel: string;
  homeAriaLabel: string;
  langSelectAria: string;
  menuToggleAria: string;
  navProduct: string;
  navCases: string;
  navCasesBadge: string;
  navCasesTip: string;
  navDownload: string;
  navPricing: string;
  navManual: string;
  navTerms: string;
  navPrivacy: string;

  heroTitle: string;
  heroLead: string;
  heroDownloadBtn: string;
  heroExploreBtn: string;
  heroMeta: string;
  heroGraphAria: string;
  heroGraphLabel: string;
  heroGraphCount: string;
  nodeSceneTitle: string;
  nodeShowTitle: string;
  nodeDialogueTitle: string;
  nodeChoiceTitle: string;
  heroCodeLabel: string;
  heroCodeDialogue: string;
  heroCodeChoice: string;
  heroCodeHint: string;
  nodeReadoutScene: string;
  nodeReadoutShow: string;
  nodeReadoutDialogue: string;
  nodeReadoutChoice: string;

  screensTitle: string;
  screensLead: string;
  screensDisclaimer: string;
  screensTablistAria: string;
  screenTabNodes: string;
  screenTabStage: string;
  screenTabDoctor: string;
  screenTabGui: string;
  screenAltNodes: string;
  screenAltStage: string;
  screenAltDoctor: string;
  screenAltGui: string;

  workflowTitle: string;
  workflowLead: string;
  workflowTablistAria: string;
  workflowTabManual: string;
  workflowTabRenNode: string;
  workflowManualCol1Title: string;
  workflowManualCol1Body: string;
  workflowManualCol2Title: string;
  workflowManualCol2Body: string;
  workflowManualCol3Title: string;
  workflowManualCol3Body: string;
  workflowManualCol4Title: string;
  workflowManualCol4Body: string;
  workflowStudioCol1Title: string;
  workflowStudioCol1Body: string;
  workflowStudioCol2Title: string;
  workflowStudioCol2Body: string;
  workflowStudioCol3Title: string;
  workflowStudioCol3Body: string;
  workflowStudioCol4Title: string;
  workflowStudioCol4Body: string;

  productTitle: string;
  productLead: string;
  featureFilterAria: string;
  filterAll: string;
  filterDone: string;
  filterPlanned: string;
  groupDoneHeading: string;
  groupDoneNote: string;
  groupPlannedHeading: string;
  groupPlannedNote: string;
  statusDone: string;
  statusPlanned: string;
  statusInProgress: string;

  feat1Title: string;
  feat1Desc: string;
  feat2Title: string;
  feat2Desc: string;
  feat3Title: string;
  feat3Desc: string;
  feat4Title: string;
  feat4Desc: string;
  feat5Title: string;
  feat5Desc: string;
  feat6Title: string;
  feat6Desc: string;

  plan1Title: string;
  plan1Desc: string;
  plan2Title: string;
  plan2Desc: string;
  plan3Title: string;
  plan3Desc: string;
  plan4Title: string;
  plan4Desc: string;

  pricingTitle: string;
  pricingLead: string;
  pricingNotice: string;
  tierFreeName: string;
  tierFreePrice: string;
  tierFreeCycle: string;
  tierFreeItem1: string;
  tierFreeItem2: string;
  tierFreeItem3: string;
  tierFreeItem4: string;
  tierFreeCta: string;

  tierProName: string;
  tierProPrice: string;
  tierProCycle: string;
  tierProItem1: string;
  tierProItem2: string;
  tierProItem3: string;
  tierProItem4: string;
  tierProCta: string;

  tierCreatorName: string;
  tierCreatorPrice: string;
  tierCreatorCycle: string;
  tierCreatorItem1: string;
  tierCreatorItem2: string;
  tierCreatorItem3: string;
  tierCreatorItem4: string;
  tierCreatorCta: string;

  cloudSubHeading: string;
  cloudSubLead: string;
  cloudTableWrapAria: string;
  cloudColPlan: string;
  cloudColPrice: string;
  cloudColStorage: string;
  cloudColSeats: string;
  cloudColBuild: string;
  cloudColState: string;
  cloudBasicPrice: string;
  cloudBasicStorage: string;
  cloudBasicSeats: string;
  cloudBasicBuild: string;
  cloudTeamPrice: string;
  cloudTeamStorage: string;
  cloudTeamSeats: string;
  cloudTeamBuild: string;

  downloadTitle: string;
  downloadLead: string;
  downloadBtn: string;
  specHeading: string;
  specLabelFile: string;
  specLabelVersion: string;
  specValueVersion: string;
  specLabelOs: string;
  specValueOs: string;
  specLabelEngine: string;
  specValueEngine: string;
  specLabelLangs: string;
  specValueLangs: string;
  specLabelSha: string;
  copyShaBtn: string;
  copyShaDone: string;
  copyShaFail: string;

  footerLangsAria: string;
  footerNote: string;
  footerContact: string;
  footerSdkNote: string;
}

export const TRANSLATIONS: Record<AppLang, TranslationDict> = {
  ko: {
    htmlLang: 'ko',
    pageTitle: 'RenNode Studio - 네이티브 비주얼 노벨 제작 에디터',
    pageDesc:
      '노드로 시나리오를 구성하고 순정 Ren’Py 스크립트로 내보내는 Windows 네이티브 비주얼 노벨 에디터.',
    skipToContent: '본문으로 건너뛰기',
    navAriaLabel: '주요 메뉴',
    homeAriaLabel: 'RenNode Studio 홈',
    langSelectAria: '언어 선택',
    menuToggleAria: '메뉴 열기',
    navProduct: '제품 설명',
    navCases: '사용 사례',
    navCasesBadge: '준비 중',
    navCasesTip: '사용 사례는 아직 등록되지 않았습니다',
    navDownload: '다운로드',
    navPricing: '요금',
    navManual: '사용법',
    navTerms: '이용약관',
    navPrivacy: '개인정보 처리방침',

    heroTitle: '순정 렌파이로 내보내는 노드 에디터.',
    heroLead:
      'C++20 네이티브 Windows 에디터에서 대사, 스테이지 배치, GUI를 시각적으로 편집합니다.',
    heroDownloadBtn: 'Windows 설치파일 다운로드',
    heroExploreBtn: '구현 기능 보기',
    heroMeta: 'Windows 10/11 (64-bit), {size}, 무료 v{version} (설치 시 GitHub Ren’Py SDK 연결)',
    heroGraphAria: '노드 그래프 예시',
    heroGraphLabel: '챕터 1 노드 흐름',
    heroGraphCount: '4개 노드',
    nodeSceneTitle: '배경 전환: 방과 후 교실',
    nodeShowTitle: '캐릭터 배치: 중앙 위치',
    nodeDialogueTitle: '대사 및 태그 자동완성',
    nodeChoiceTitle: '분기 선택지 연결',
    heroCodeLabel: '실시간 역변환 출력',
    heroCodeDialogue: 'e "방과 후 {b}시간{/b} 있어?"',
    heroCodeChoice: 'menu:\n  "함께 남는다":\n    jump rooftop',
    heroCodeHint: 'UTF-8 | Ren’Py 8.3~8.6 | 노드 24종 지원 | 저장됨',
    nodeReadoutScene: '스테이지: dissolve 전환 적용 | 코드 닥터 경고 0건',
    nodeReadoutShow: '스테이지: 중앙 배치, 휠 배율 1.00x | 코드 닥터 경고 0건',
    nodeReadoutDialogue: '인라인 태그: @ / # 자동완성 적용 ({b} 태그) | 코드 닥터 0건',
    nodeReadoutChoice: '분기 대상: label rooftop 연결 검증 완료 | 코드 닥터 0건',

    screensTitle: '실제 작업 화면 미리보기',
    screensLead:
      '노드 그래프, 캐릭터 배치, 코드 닥터, GUI 프리셋 에디터를 하나의 네이티브 창에서 다룹니다.',
    screensDisclaimer: '개발 중인 이미지입니다. 실제 정식 출시에서는 달라질 수 있습니다.',
    screensTablistAria: '앱 화면 선택',
    screenTabNodes: '노드 에디터',
    screenTabStage: '캐릭터 배치',
    screenTabDoctor: '코드 닥터',
    screenTabGui: 'GUI 프리셋',
    screenAltNodes: 'RenNode Studio 노드 에디터 화면',
    screenAltStage: 'RenNode Studio 캐릭터 스테이지 드래그 배치 화면',
    screenAltDoctor: 'RenNode Studio 코드 닥터 진단 패널 화면',
    screenAltGui: 'RenNode Studio 타이틀 GUI 프리셋 편집기 화면',

    workflowTitle: '직접 스크립트 작성과 노드 작업의 차이',
    workflowLead:
      '텍스트 에디터로 일일이 좌표를 맞추던 작업을 시각적 노드와 실시간 스테이지로 대체합니다.',
    workflowTablistAria: '작업 방식 비교',
    workflowTabManual: '직접 .rpy 작성',
    workflowTabRenNode: 'RenNode Studio',
    workflowManualCol1Title: '수동 들여쓰기와 라벨 추적',
    workflowManualCol1Body:
      '줄 맞춤 실수나 끊어진 jump 대상은 게임 실행 전까지 찾기 어렵습니다.',
    workflowManualCol2Title: '좌표와 배율 수치 추측',
    workflowManualCol2Body:
      'xpos, ypos, zoom 숫자를 고치고 매번 게임을 다시 켜서 위치를 확인해야 합니다.',
    workflowManualCol3Title: '문법 태그 수동 입력',
    workflowManualCol3Body:
      '중괄호 태그 짝이 어긋나거나 변수 이름을 잘못 써도 대사 입력 중에는 알 수 없습니다.',
    workflowManualCol4Title: '스크린 코드 직접 편집',
    workflowManualCol4Body:
      '타이틀, 저장 슬롯, 퀵 메뉴 배치를 screens.rpy 코드로 직접 계산해 고쳐야 합니다.',

    workflowStudioCol1Title: '노드와 코드 양방향 동기화',
    workflowStudioCol1Body:
      '24종 노드를 챕터별 .rpy로 내보내고, 직접 고친 코드도 노드로 다시 불러옵니다.',
    workflowStudioCol2Title: '스테이지 드래그 및 휠 크기 조절',
    workflowStudioCol2Body:
      '미리보기 화면에서 캐릭터를 마우스로 끌어 위치를 잡고 우상단 핸들과 휠로 배율을 맞춥니다.',
    workflowStudioCol3Title: '인라인 태그와 코드 닥터',
    workflowStudioCol3Body:
      '@ 또는 # 입력 시 태그 목록을 띄우고, 코드 닥터가 문법과 이름 오타 노드를 강조합니다.',
    workflowStudioCol4Title: '노코드 GUI 프리셋 에디터',
    workflowStudioCol4Body:
      '가이드선 정렬, 시스템 폰트 지정, 슬롯 구성, 프리셋(.zip) 내보내기를 코드 없이 편집합니다.',

    productTitle: '현재 구현된 기능과 앞으로 만들 기능',
    productLead:
      '기획안 체크리스트 기준으로 현재 구현된 V1.0 기능과 향후 로드맵을 구분했습니다.',
    featureFilterAria: '기능 상태 필터',
    filterAll: '전체 보기',
    filterDone: '구현 완료',
    filterPlanned: '구현 예정',
    groupDoneHeading: '현재 구현 완료 (V1.0 코어 에디터)',
    groupDoneNote: '설치파일에서 바로 실행하고 검증할 수 있는 기능입니다.',
    groupPlannedHeading: '앞으로 구현할 기능 (V1.0 잔여, V2.0)',
    groupPlannedNote: '기획안 로드맵에 포함된 향후 업데이트 항목입니다.',
    statusDone: '구현 완료',
    statusPlanned: '구현 예정',
    statusInProgress: '구현 중',

    feat1Title: '노드와 순정 .rpy 양방향 자동 변환',
    feat1Desc:
      '24종 노드를 챕터별 .rpy로 컴파일하고 수동 수정 코드도 노드로 역변환하며 고급 파이썬 블록을 보존합니다.',
    feat2Title: '실시간 프리뷰와 드래그 배치',
    feat2Desc:
      '스테이지에서 캐릭터 위치와 배율을 드래그·휠로 조절하고 다중 오디오, 영상, GIF/WebP/APNG를 재생합니다.',
    feat3Title: '인라인 태그 자동완성과 코드 닥터',
    feat3Desc:
      '대사창 @/# 태그 자동완성과 함께 문법·대사·이름 오타 노드를 검출해 수정, 보류, 실수 아님으로 관리합니다.',
    feat4Title: '노코드 GUI 프리셋 에디터',
    feat4Desc:
      '타이틀·대화·메뉴·저장·설정 화면을 가이드선으로 정렬하고 시스템 폰트와 프리셋(.zip) 내보내기를 지원합니다.',
    feat5Title: '순정 .rpy 무료 임포트와 역변환 차단',
    feat5Desc:
      '평문 .rpy 프로젝트를 무료 임포트하되 .exe, .rpa, 원본 없는 .rpyc, 디컴파일 흔적은 차단합니다.',
    feat6Title: 'Ren’Py SDK 비내장 연동과 로컬 빌드',
    feat6Desc:
      '공식 GitHub SDK를 SHA-256 검증 후 연결해 Win/Mac/Linux/Web/Android 로컬 빌드와 5개 언어 튜토리얼을 제공합니다.',

    plan1Title: 'Creator Edition 실무 도구',
    plan1Desc:
      '고유명사 용어집 기반 다국어 .csv/.xlsx 매니저, 체험판/DLC 멀티 패키저, Steam 도전과제 노드를 구현할 예정입니다.',
    plan2Title: '클라우드 저장과 실시간 팀 협업 (V2.0)',
    plan2Desc:
      'Yjs CRDT 동시 편집, 팀원 커서 및 Soft Lock 공유, 클라우드 자동 저장과 서버 자동 빌드를 구축할 예정입니다.',
    plan3Title: '프라이버시 기반 로컬 AI 조수 (V2.0)',
    plan3Desc:
      '원문을 외부 전송하지 않는 Zero-Text 통계와 경량 로컬 모델 기반 오타 QA, 연출 추천을 추가할 예정입니다.',
    plan4Title: '아카이브 암호화 및 에셋 스토어 (V2.0)',
    plan4Desc:
      '자체 스트림 암호화(Pro 이상), 등록비 0원 글로벌 에셋 스토어(성적 요소 원천 금지), 봉투 암호화와 자체 미디어 뷰어를 구현할 예정입니다.',

    pricingTitle: '기본 무료, 유료 플랜은 1회 결제 영구 적용',
    pricingLead:
      '코어 에디터는 무료이며 유료 에디션은 1회 결제로 영구 적용됩니다. Pro 이상 에디션에서는 선택형 클라우드 구독으로 실시간 팀 협업을 사용할 수 있습니다.',
    pricingNotice:
      '현재 프로토타입 단계에서는 결제를 받지 않습니다. 무료 버전은 비상업 전용(타이틀 워터마크 삽입)이며, 상업 이용은 유료 플랜에서 지원됩니다.',

    tierFreeName: 'Free',
    tierFreePrice: '₩0',
    tierFreeCycle: '무료 영구 사용, 상업 이용 불가 (비상업 전용)',
    tierFreeItem1: 'V1.0 코어 에디터 및 노드/GUI 편집 전체',
    tierFreeItem2: '순정 .rpy 무료 임포트 및 로컬 플랫폼 빌드',
    tierFreeItem3: '5개 언어 UI 및 공식 튜토리얼 프로젝트',
    tierFreeItem4: '타이틀 화면 워터마크 삽입 및 상업 이용 불가',
    tierFreeCta: '무료 다운로드',

    tierProName: 'Pro',
    tierProPrice: '₩15,000 ~ ₩19,000',
    tierProCycle: '1회 결제 영구 적용, 상업 이용 가능',
    tierProItem1: 'Free의 모든 V1.0 코어 에디터 기능 포함',
    tierProItem2: '워터마크 완전 제거 및 상업 이용 가능',
    tierProItem3: '자체 아카이브 스트림 암호화 (On/Off)',
    tierProItem4: '실시간 팀 협업 (클라우드 구독 시 팀 생성·초대)',
    tierProCta: '결제 기능 구현 전 (결제 불가)',

    tierCreatorName: 'Creator Edition',
    tierCreatorPrice: '₩29,000 ~ ₩35,000',
    tierCreatorCycle: '1회 결제 영구 적용, 상업 이용 가능',
    tierCreatorItem1: 'Pro 전체 기능 포함 (워터마크 제거, 상업 이용 가능)',
    tierCreatorItem2: '다국어 로컬라이징 매니저 (.csv/.xlsx)',
    tierCreatorItem3: '원클릭 멀티 빌드 및 체험판/DLC 패키저',
    tierCreatorItem4: 'Steam SDK 도전과제 및 V2.0 로컬 AI 조수',
    tierCreatorCta: '결제 기능 구현 전 (결제 불가)',

    cloudSubHeading: '선택형 클라우드 구독 서비스 (Pro / Creator 전용)',
    cloudSubLead:
      '에디터 영구 라이선스와 별개로, 팀 협업이 필요한 방장만 선택해 구독하는 월간 애드온입니다. 클라우드 저장과 실시간 협업은 v1.1부터 제공되며, 초대받은 팀원은 무료 플랜으로도 참여할 수 있습니다. 클라우드 빌드와 결제는 준비 중입니다.',
    cloudTableWrapAria: '클라우드 구독 플랜 표',
    cloudColPlan: '구독 플랜',
    cloudColPrice: '예정 요금 (연 결제 시 2개월 무료)',
    cloudColStorage: '클라우드 용량',
    cloudColSeats: '동시 작업 인원',
    cloudColBuild: '클라우드 빌드',
    cloudColState: '개발 상태',
    cloudBasicPrice: '월 ₩5,900 ($4.99)',
    cloudBasicStorage: '20 GB',
    cloudBasicSeats: '최대 2명',
    cloudBasicBuild: '월 20회 예정 (로컬 무제한)',
    cloudTeamPrice: '월 ₩12,900 ($9.99)',
    cloudTeamStorage: '60 GB',
    cloudTeamSeats: '최대 5명 (방장 1명 구독)',
    cloudTeamBuild: '월 60회 예정 (로컬 무제한)',

    downloadTitle: 'Windows 설치파일을 지금 내려받으세요',
    downloadLead:
      'RenNode Studio는 Ren’Py SDK를 내장하지 않습니다. 설치 중 또는 앱 설정에서 GitHub 공식 릴리스를 SHA-256 검증 후 연결합니다.',
    downloadBtn: '{file} 다운로드',
    specHeading: '빌드 배포 사양',
    specLabelFile: '설치 파일',
    specLabelVersion: '버전 및 용량',
    specValueVersion: '{version} ({size})',
    specLabelOs: '지원 운영체제',
    specValueOs: 'Windows 10 / 11 (64-bit)',
    specLabelEngine: '네이티브 엔진',
    specValueEngine: 'C++20, Win32, Direct2D (외부 의존성 0)',
    specLabelLangs: '지원 언어',
    specValueLangs: '한국어, English, 日本語, 简体中文, 繁體中文',
    specLabelSha: 'SHA-256',
    copyShaBtn: '복사',
    copyShaDone: 'SHA-256 해시를 복사했습니다.',
    copyShaFail: '클립보드를 사용할 수 없습니다. 해시를 직접 선택해 Ctrl+C로 복사하세요.',

    footerLangsAria: '지원 언어 바로가기',
    footerNote:
      'RenNode Studio 프로토타입 안내 페이지. 현재 무료 V1.0 네이티브 코어 에디터 설치파일만 배포하며, 유료 결제는 아직 열려 있지 않습니다.',
    footerContact: '문의 및 연락',
    footerSdkNote: 'Ren’Py SDK는 앱에 포함되지 않으며 사용자 선택에 따라 공식 GitHub 릴리스에서 내려받습니다.',
  },

  en: {
    htmlLang: 'en',
    pageTitle: 'RenNode Studio - Native Visual Novel Editor',
    pageDesc:
      'A Windows native visual novel editor in C++20 that turns node graphs into clean Ren’Py scripts.',
    skipToContent: 'Skip to content',
    navAriaLabel: 'Primary navigation',
    homeAriaLabel: 'RenNode Studio home',
    langSelectAria: 'Select language',
    menuToggleAria: 'Toggle navigation menu',
    navProduct: 'Product',
    navCases: 'Use Cases',
    navCasesBadge: 'Soon',
    navCasesTip: 'Use cases are not published yet',
    navDownload: 'Download',
    navPricing: 'Pricing',
    navManual: 'User Guide',
    navTerms: 'Terms',
    navPrivacy: 'Privacy',

    heroTitle: 'Node editor for clean Ren’Py games.',
    heroLead:
      'Edit dialogue, stage placement, and GUI layouts visually inside a C++20 native Windows editor.',
    heroDownloadBtn: 'Download Windows Installer',
    heroExploreBtn: 'See features',
    heroMeta: 'Windows 10/11 (64-bit), {size}, Free v{version} (links GitHub Ren’Py SDK on setup)',
    heroGraphAria: 'Interactive node graph sample',
    heroGraphLabel: 'Chapter 1 node flow',
    heroGraphCount: '4 nodes',
    nodeSceneTitle: 'Scene switch: After-school room',
    nodeShowTitle: 'Character placement: Center stage',
    nodeDialogueTitle: 'Dialogue and inline tag completion',
    nodeChoiceTitle: 'Branching choice route',
    heroCodeLabel: 'Live compiled output',
    heroCodeDialogue: 'e "Free {b}after school{/b}?"',
    heroCodeChoice: 'menu:\n  "Stay together":\n    jump rooftop',
    heroCodeHint: 'UTF-8 | Ren’Py 8.3~8.6 | 24 node types | Saved',
    nodeReadoutScene: 'Stage: dissolve transition | Code Doctor: 0 issues',
    nodeReadoutShow: 'Stage: centered placement, wheel zoom 1.00x | Code Doctor: 0 issues',
    nodeReadoutDialogue: 'Inline tags: @ / # autocomplete ({b} tag) | Code Doctor: 0 issues',
    nodeReadoutChoice: 'Branch target: label rooftop verified | Code Doctor: 0 issues',

    screensTitle: 'Inside the native editor',
    screensLead:
      'Edit node graphs, live character staging, Code Doctor fixes, and GUI presets inside one Windows window.',
    screensDisclaimer:
      'Work-in-progress preview screenshots. Interface details may change before final release.',
    screensTablistAria: 'Select application screen',
    screenTabNodes: 'Node Editor',
    screenTabStage: 'Stage Placement',
    screenTabDoctor: 'Code Doctor',
    screenTabGui: 'GUI Presets',
    screenAltNodes: 'RenNode Studio node graph editor screen',
    screenAltStage: 'RenNode Studio character stage drag placement screen',
    screenAltDoctor: 'RenNode Studio Code Doctor diagnostics panel screen',
    screenAltGui: 'RenNode Studio title screen GUI preset editor',

    workflowTitle: 'Hand-coded scripts versus visual node editing',
    workflowLead:
      'Replace blind coordinate guessing and indentation fixes with a live stage and structured nodes.',
    workflowTablistAria: 'Workflow comparison',
    workflowTabManual: 'Manual .rpy editing',
    workflowTabRenNode: 'RenNode Studio',
    workflowManualCol1Title: 'Manual indentation and jump tracking',
    workflowManualCol1Body:
      'Spacing mistakes or broken jump labels often stay hidden until you launch the game.',
    workflowManualCol2Title: 'Trial-and-error coordinates',
    workflowManualCol2Body:
      'Every xpos, ypos, or zoom adjustment requires editing numbers and reloading the build.',
    workflowManualCol3Title: 'Unchecked text tags',
    workflowManualCol3Body:
      'Unclosed brace tags or misspelled character IDs are easy to miss in plain text files.',
    workflowManualCol4Title: 'Coding screen layouts by hand',
    workflowManualCol4Body:
      'Title screens, save slots, and quick menus must be positioned inside screens.rpy.',

    workflowStudioCol1Title: 'Two-way node and .rpy sync',
    workflowStudioCol1Body:
      'Compiles 24 node types into per-chapter .rpy files and parses manual edits back into nodes.',
    workflowStudioCol2Title: 'Direct stage drag and wheel zoom',
    workflowStudioCol2Body:
      'Drag characters directly on the preview stage and adjust scale with the corner handle or mouse wheel.',
    workflowStudioCol3Title: 'Inline tags and Code Doctor',
    workflowStudioCol3Body:
      'Type @ or # for inline tag suggestions while Code Doctor flags syntax and name typos.',
    workflowStudioCol4Title: 'No-code GUI preset editor',
    workflowStudioCol4Body:
      'Align screen elements with guides, pick installed system fonts, and export preset (.zip) packs.',

    productTitle: 'What is built today and what comes next',
    productLead:
      'Based on our specification checklist, implemented V1.0 features are listed separately from upcoming roadmap items.',
    featureFilterAria: 'Feature status filter',
    filterAll: 'All items',
    filterDone: 'Implemented',
    filterPlanned: 'Planned',
    groupDoneHeading: 'Implemented now (V1.0 Core Editor)',
    groupDoneNote: 'Included and ready to run in the current Windows installer.',
    groupPlannedHeading: 'Planned roadmap (Remaining V1.0, V2.0)',
    groupPlannedNote: 'Scheduled items tracked in the product checklist.',
    statusDone: 'Implemented',
    statusPlanned: 'Planned',
    statusInProgress: 'In progress',

    feat1Title: 'Bidirectional Node and Clean .rpy Sync',
    feat1Desc:
      'Compiles 24 node types into chapter .rpy scripts and parses manual edits back while preserving Python code blocks.',
    feat2Title: 'Live Stage Preview and Drag Placement',
    feat2Desc:
      'Drag character position and wheel-zoom on stage with multi-track audio, video, and GIF/WebP/APNG playback.',
    feat3Title: 'Inline Tag Autocomplete and Code Doctor',
    feat3Desc:
      'Suggests @/# tags inline and detects syntax, dialogue, and name typos with Fix, Defer, or Ignore actions.',
    feat4Title: 'No-Code GUI Preset Editor',
    feat4Desc:
      'Edit title, dialogue, menu, save, and settings screens with alignment guides, system fonts, and preset (.zip) export.',
    feat5Title: 'Free Plain .rpy Import and Anti-Decompile Guard',
    feat5Desc:
      'Imports plain .rpy projects into nodes while blocking .exe, .rpa, sourceless .rpyc, and decompiled artifacts.',
    feat6Title: 'External Ren’Py SDK Linking and Local Builds',
    feat6Desc:
      'Connects official GitHub SDK releases via SHA-256 verification for Win/Mac/Linux/Web/Android builds and 5-language tutorials.',

    plan1Title: 'Creator Edition Production Tools',
    plan1Desc:
      'Adds a glossary-backed .csv/.xlsx localization manager, tag-based demo/DLC multi-packager, and Steam achievement nodes.',
    plan2Title: 'Cloud Save and Real-Time Collaboration (V2.0)',
    plan2Desc:
      'Adds Yjs CRDT co-editing, live cursor and Soft Lock indicators, cloud auto-save, and server-side Android/Mac/Web builds.',
    plan3Title: 'Privacy-First Local AI Assistant (V2.0)',
    plan3Desc:
      'Adds opt-in Zero-Text staging telemetry and an optional local model for terminology QA, pacing hints, and manual help.',
    plan4Title: 'Archive Encryption and Asset Store (V2.0)',
    plan4Desc:
      'Adds custom stream archive encryption (Pro+), a zero-listing-fee global Asset Store (sexual content prohibited), envelope encryption, and a built-in media viewer.',

    pricingTitle: 'Free core editor, lifetime one-time paid plans',
    pricingLead:
      'The core editor is free. Paid editions are a single one-time payment for perpetual access, and Pro or higher can add an optional cloud subscription for real-time team collaboration.',
    pricingNotice:
      'Payment checkout is not open yet in this prototype. The Free edition includes a watermark and is limited to non-commercial use; commercial use requires a paid plan.',

    tierFreeName: 'Free',
    tierFreePrice: '₩0 / $0',
    tierFreeCycle: 'Free forever, non-commercial only (no commercial use)',
    tierFreeItem1: 'Full V1.0 core node and GUI editor',
    tierFreeItem2: 'Free plain .rpy import and local platform builds',
    tierFreeItem3: '5-language UI and official tutorial projects',
    tierFreeItem4: 'Title-screen watermark included; commercial use not permitted',
    tierFreeCta: 'Download Free',

    tierProName: 'Pro',
    tierProPrice: '₩15,000 ~ ₩19,000 (~$11~$14)',
    tierProCycle: 'One-time payment, lifetime license, commercial use allowed',
    tierProItem1: 'All Free V1.0 core editor capabilities',
    tierProItem2: 'Watermark removed and commercial use allowed',
    tierProItem3: 'Custom archive stream encryption (On/Off)',
    tierProItem4: 'Real-time team collaboration (create and invite with a cloud plan)',
    tierProCta: 'Checkout not yet open',

    tierCreatorName: 'Creator Edition',
    tierCreatorPrice: '₩29,000 ~ ₩35,000 (~$21~$25)',
    tierCreatorCycle: 'One-time payment, lifetime license, commercial use allowed',
    tierCreatorItem1: 'Includes all Pro features (no watermark, commercial use allowed)',
    tierCreatorItem2: 'Game localization manager (.csv/.xlsx)',
    tierCreatorItem3: 'One-click multi-build and demo/DLC packager',
    tierCreatorItem4: 'Steam SDK achievements and V2.0 local AI assistant',
    tierCreatorCta: 'Checkout not yet open',

    cloudSubHeading: 'Optional Cloud Subscription Add-on (Pro / Creator only)',
    cloudSubLead:
      'Separate from lifetime editor licenses, this is a monthly add-on that only the team host subscribes to. Cloud storage and real-time co-editing are available from v1.1, and invited teammates can join on the Free plan. Cloud builds and checkout are still in preparation.',
    cloudTableWrapAria: 'Optional cloud subscription plans table',
    cloudColPlan: 'Plan',
    cloudColPrice: 'Planned Price (2 mo free yearly)',
    cloudColStorage: 'Storage',
    cloudColSeats: 'Concurrent Users',
    cloudColBuild: 'Cloud Builds',
    cloudColState: 'Status',
    cloudBasicPrice: '₩5,900 / mo ($4.99)',
    cloudBasicStorage: '20 GB',
    cloudBasicSeats: 'Up to 2 seats',
    cloudBasicBuild: '20 / month, planned (local unlimited)',
    cloudTeamPrice: '₩12,900 / mo ($9.99)',
    cloudTeamStorage: '60 GB',
    cloudTeamSeats: 'Up to 5 seats (host only pays)',
    cloudTeamBuild: '60 / month, planned (local unlimited)',

    downloadTitle: 'Download the Windows installer',
    downloadLead:
      'RenNode Studio does not bundle the Ren’Py SDK. Connect an official GitHub release with SHA-256 verification during setup or in app settings.',
    downloadBtn: 'Download {file}',
    specHeading: 'Release Build Details',
    specLabelFile: 'Installer file',
    specLabelVersion: 'Version and size',
    specValueVersion: '{version} ({size})',
    specLabelOs: 'Operating system',
    specValueOs: 'Windows 10 / 11 (64-bit)',
    specLabelEngine: 'Native stack',
    specValueEngine: 'C++20, Win32, Direct2D (zero external deps)',
    specLabelLangs: 'UI languages',
    specValueLangs: '한국어, English, 日本語, 简体中文, 繁體中文',
    specLabelSha: 'SHA-256',
    copyShaBtn: 'Copy',
    copyShaDone: 'Copied SHA-256 checksum.',
    copyShaFail: 'Clipboard access unavailable. Select the checksum and press Ctrl+C.',

    footerLangsAria: 'Supported language shortcuts',
    footerNote:
      'RenNode Studio prototype site. Only the free V1.0 native Windows installer is distributed right now; paid billing is not yet active.',
    footerContact: 'Contact',
    footerSdkNote:
      'The Ren’Py SDK is not bundled inside the app and is downloaded optionally from official GitHub releases.',
  },

  ja: {
    htmlLang: 'ja',
    pageTitle: 'RenNode Studio - ネイティブビジュアルノベル制作エディター',
    pageDesc:
      'ノード構成から純正Ren’Pyスクリプトを書き出す、C++20製のWindowsネイティブビジュアルノベルエディター。',
    skipToContent: '本文へスキップ',
    navAriaLabel: 'メインメニュー',
    homeAriaLabel: 'RenNode Studio ホーム',
    langSelectAria: '言語を選択',
    menuToggleAria: 'メニューを開く',
    navProduct: '製品説明',
    navCases: '導入事例',
    navCasesBadge: '準備中',
    navCasesTip: '導入事例はまだ公開されていません',
    navDownload: 'ダウンロード',
    navPricing: '料金',
    navManual: '使い方',
    navTerms: '利用規約',
    navPrivacy: 'プライバシーポリシー',

    heroTitle: '純正Ren’Py対応のノード制作エディター。',
    heroLead:
      'C++20ネイティブのWindowsエディターで、セリフ・ステージ配置・GUIを視覚的に編集します。',
    heroDownloadBtn: 'Windowsインストーラーをダウンロード',
    heroExploreBtn: '実装機能を見る',
    heroMeta: 'Windows 10/11 (64-bit), {size}, v{version} 無料 (導入時にGitHubのRen’Py SDKを連携)',
    heroGraphAria: 'ノードグラフの例',
    heroGraphLabel: 'チャプター1 ノードフロー',
    heroGraphCount: '4ノード',
    nodeSceneTitle: '背景切替: 放課後の教室',
    nodeShowTitle: '立ち絵配置: 中央ステージ',
    nodeDialogueTitle: 'セリフとインラインタグ補完',
    nodeChoiceTitle: '選択肢分岐の接続',
    heroCodeLabel: 'リアルタイム出力',
    heroCodeDialogue: 'e "放課後に{b}予定{/b}ある？"',
    heroCodeChoice: 'menu:\n  "教室に残る":\n    jump rooftop',
    heroCodeHint: 'UTF-8 | Ren’Py 8.3~8.6 | 24種ノード対応 | 保存済み',
    nodeReadoutScene: 'ステージ: dissolve 切替適用 | Code Doctor 問題 0件',
    nodeReadoutShow: 'ステージ: 中央配置, ホイール倍率 1.00x | Code Doctor 問題 0件',
    nodeReadoutDialogue: 'インラインタグ: @ / # 補完 ({b} タグ) | Code Doctor 0件',
    nodeReadoutChoice: '分岐先: label rooftop 検証済み | Code Doctor 問題 0件',

    screensTitle: '実際の制作画面プレビュー',
    screensLead:
      'ノードグラフ、立ち絵配置、コードドクター、GUIプリセット編集を一つのネイティブ画面で行えます。',
    screensDisclaimer:
      '開発中の画像です。実際の正式リリース版では仕様や見た目が変更される場合があります。',
    screensTablistAria: 'アプリ画面の切り替え',
    screenTabNodes: 'ノードエディター',
    screenTabStage: '立ち絵配置',
    screenTabDoctor: 'コードドクター',
    screenTabGui: 'GUIプリセット',
    screenAltNodes: 'RenNode Studio ノードエディター画面',
    screenAltStage: 'RenNode Studio キャラクターステージ配置画面',
    screenAltDoctor: 'RenNode Studio コードドクター診断パネル画面',
    screenAltGui: 'RenNode Studio タイトル画面GUIプリセットエディター',

    workflowTitle: '手書きスクリプトとノード編集の違い',
    workflowLead:
      '数値の勘に頼る座標調整やインデント修正を、ライブステージとノードで置き換えます。',
    workflowTablistAria: '作業方式の比較',
    workflowTabManual: '.rpy を直接記述',
    workflowTabRenNode: 'RenNode Studio',
    workflowManualCol1Title: '手動のインデントとジャンプ追跡',
    workflowManualCol1Body:
      '字下げのずれや存在しないjump先は、ゲームを起動するまで気づきにくい問題です。',
    workflowManualCol2Title: '数値入力による座標の試行錯誤',
    workflowManualCol2Body:
      'xpos、ypos、zoomを書き換えるたびに再起動して見た目を確認する必要があります。',
    workflowManualCol3Title: 'テキストタグの手動入力',
    workflowManualCol3Body:
      '閉じ忘れのタグやキャラクターIDの打ち間違いを入力中に検出しづらい構造です。',
    workflowManualCol4Title: 'スクリーンコードの直接修正',
    workflowManualCol4Body:
      'タイトルやセーブスロットの配置変更をscreens.rpyのコード上で調整します。',

    workflowStudioCol1Title: 'ノードとコードの双方向同期',
    workflowStudioCol1Body:
      '24種のノードを章ごとの.rpyに出力し、手修正したコードもノードへ再変換します。',
    workflowStudioCol2Title: 'ステージドラッグとホイール拡大縮小',
    workflowStudioCol2Body:
      'プレビュー上で立ち絵を直接ドラッグし、右上ハンドルやホイールで倍率を調整します。',
    workflowStudioCol3Title: 'タグ補完とコードドクター',
    workflowStudioCol3Body:
      '@または#でタグ候補を表示し、コードドクターが構文や名称の誤字を強調表示します。',
    workflowStudioCol4Title: 'ノーコードGUIプリセット編集',
    workflowStudioCol4Body:
      'ガイド線整列、システムフォント指定、スロット構成、プリセット(.zip)書き出しをGUIで完結できます。',

    productTitle: '実装済みの機能と今後の開発計画',
    productLead:
      '企画チェックリストに基づき、現在使えるV1.0機能と今後の実装予定を分けて掲載しています。',
    featureFilterAria: '機能ステータスフィルター',
    filterAll: 'すべて',
    filterDone: '実装済み',
    filterPlanned: '実装予定',
    groupDoneHeading: '現在実装済み (V1.0 コアエディター)',
    groupDoneNote: '配布中のインストーラーですぐに利用できる機能です。',
    groupPlannedHeading: '今後実装予定 (V1.0残項目, V2.0)',
    groupPlannedNote: 'ロードマップ上で計画されている機能です。',
    statusDone: '実装済み',
    statusPlanned: '実装予定',
    statusInProgress: '開発中',

    feat1Title: 'ノードと純正.rpyの双方向自動変換',
    feat1Desc:
      '24種ノードを章別.rpyへコンパイルし、手修正コードもPythonブロックを保ったままノードへ再変換します。',
    feat2Title: 'リアルタイムプレビューとドラッグ配置',
    feat2Desc:
      'ステージ上で立ち絵の位置と倍率をドラッグ・ホイール調整し、音声・動画・GIF/WebP/APNGを再生します。',
    feat3Title: 'インラインタグ補完とコードドクター',
    feat3Desc:
      '@や#のタグ補完に加え、構文・セリフ・名称の誤字を検出して修正・保留・対象外で管理します。',
    feat4Title: 'ノーコードGUIプリセットエディター',
    feat4Desc:
      'タイトル・会話・メニュー・セーブ・設定画面をガイド線で配置し、システムフォント適用やプリセット(.zip)書き出しに対応します。',
    feat5Title: '純正.rpy無料インポートと逆コンパイル防止',
    feat5Desc:
      '平文.rpyプロジェクトを自動変換する一方、.exe、.rpa、元ソースのない.rpyc、逆コンパイル済みファイルは遮断します。',
    feat6Title: 'Ren’Py SDK非同梱連携とローカルビルド',
    feat6Desc:
      'GitHub公式SDKをSHA-256検証付きで接続し、Win/Mac/Linux/Web/Androidビルドと5言語チュートリアルを提供します。',

    plan1Title: 'Creator Edition 実務機能',
    plan1Desc:
      '固有名詞用語集に基づく多言語.csv/.xlsx管理、体験版/DLCマルチパッケージャー、Steam実績ノードを実装予定です。',
    plan2Title: 'クラウド保存とリアルタイム共同編集 (V2.0)',
    plan2Desc:
      'Yjs CRDT同時編集、カーソルとSoft Lock共有、クラウド自動保存、サーバー自動ビルドを構築予定です。',
    plan3Title: 'プライバシー保護型ローカルAIアシスタント (V2.0)',
    plan3Desc:
      '本文を外部送信しないZero-Text統計と、軽量ローカルモデルによる誤字QA・演出提案を搭載予定です。',
    plan4Title: '独自アーカイブ暗号化とアセットストア (V2.0)',
    plan4Desc:
      'Pro以上のストリーム暗号化、登録料0円のグローバルアセットストア（性的要素原則禁止）、エンベロープ暗号化と独自メディアビューアを搭載予定です。',

    pricingTitle: '基本無料、有料プランは買い切りで永久適用',
    pricingLead:
      'コアエディターは無料です。有料エディションは1回の購入で永久に利用でき、Pro以上では任意のクラウド月額プランでリアルタイムのチーム共同編集を利用できます。',
    pricingNotice:
      '現在はプロトタイプ段階のため決済機能は未実装です。無料版は透かしが挿入され商用利用不可、商用利用は有料プランで対応します。',

    tierFreeName: 'Free',
    tierFreePrice: '₩0 / 無料',
    tierFreeCycle: '基本無料・商用利用不可 (非商用のみ)',
    tierFreeItem1: 'V1.0 コアノードおよびGUIエディター全機能',
    tierFreeItem2: '純正.rpy無料インポートとローカルビルド',
    tierFreeItem3: '5言語UIおよび公式チュートリアルプロジェクト',
    tierFreeItem4: 'タイトル画面に透かし挿入・商用利用不可',
    tierFreeCta: '無料ダウンロード',

    tierProName: 'Pro',
    tierProPrice: '₩15,000 ~ ₩19,000 (~$11~$14)',
    tierProCycle: '1回決済で永久適用・商用利用可能',
    tierProItem1: 'FreeのすべてのV1.0コア機能を含む',
    tierProItem2: '透かし完全解除・商用利用可能',
    tierProItem3: '独自アーカイブストリーム暗号化 (On/Off)',
    tierProItem4: 'リアルタイムのチーム共同編集（クラウドプランでチーム作成・招待）',
    tierProCta: '決済機能は準備中',

    tierCreatorName: 'Creator Edition',
    tierCreatorPrice: '₩29,000 ~ ₩35,000 (~$21~$25)',
    tierCreatorCycle: '1回決済で永久適用・商用利用可能',
    tierCreatorItem1: 'Proの全機能を含む (透かし解除・商用利用可能)',
    tierCreatorItem2: '多言語ローカライズ管理 (.csv/.xlsx)',
    tierCreatorItem3: 'ワンクリックマルチビルド・体験版/DLC分離',
    tierCreatorItem4: 'Steam SDK実績連携およびV2.0ローカルAI',
    tierCreatorCta: '決済機能は準備中',

    cloudSubHeading: '任意クラウドサブスクリプション (Pro / Creator専用)',
    cloudSubLead:
      '買い切りライセンスとは別に、チームのホストだけが契約する月額オプションです。クラウド保存とリアルタイム共同編集はv1.1から提供しており、招待されたメンバーはFreeプランでも参加できます。クラウドビルドと決済は準備中です。',
    cloudTableWrapAria: 'クラウドサブスクリプション料金表',
    cloudColPlan: 'プラン',
    cloudColPrice: '予定料金 (年払いで2か月無料)',
    cloudColStorage: '容量',
    cloudColSeats: '同時作業人数',
    cloudColBuild: 'クラウドビルド',
    cloudColState: '開発状況',
    cloudBasicPrice: '月額 ₩5,900 ($4.99)',
    cloudBasicStorage: '20 GB',
    cloudBasicSeats: '最大2名',
    cloudBasicBuild: '月20回 予定 (ローカル無制限)',
    cloudTeamPrice: '月額 ₩12,900 ($9.99)',
    cloudTeamStorage: '60 GB',
    cloudTeamSeats: '最大5名 (ホスト1名契約)',
    cloudTeamBuild: '月60回 予定 (ローカル無制限)',

    downloadTitle: 'Windowsインストーラーを入手',
    downloadLead:
      'RenNode StudioはRen’Py SDKを内蔵していません。セットアップ時またはアプリ設定から公式GitHubリリースをSHA-256検証して接続します。',
    downloadBtn: '{file} をダウンロード',
    specHeading: 'ビルド配布情報',
    specLabelFile: 'インストーラー',
    specLabelVersion: 'バージョンとサイズ',
    specValueVersion: '{version} ({size})',
    specLabelOs: '対応OS',
    specValueOs: 'Windows 10 / 11 (64-bit)',
    specLabelEngine: 'ネイティブ構成',
    specValueEngine: 'C++20, Win32, Direct2D (外部依存ゼロ)',
    specLabelLangs: '対応言語',
    specValueLangs: '한국어, English, 日本語, 简体中文, 繁體中文',
    specLabelSha: 'SHA-256',
    copyShaBtn: 'コピー',
    copyShaDone: 'SHA-256をコピーしました。',
    copyShaFail: 'クリップボードにコピーできませんでした。文字列を選択してCtrl+Cでコピーしてください。',

    footerLangsAria: '対応言語の切り替えリンク',
    footerNote:
      'RenNode Studio プロトタイプ案内ページ。現在は無料のV1.0ネイティブ版インストーラーのみ公開しており、有料決済はまだ提供していません。',
    footerContact: 'お問い合わせ',
    footerSdkNote:
      'Ren’Py SDKはアプリ内に含まれず、ユーザーの同意によりGitHub公式リリースから取得します。',
  },

  'zh-Hans': {
    htmlLang: 'zh-Hans',
    pageTitle: 'RenNode Studio - 原生视觉小说制作编辑器',
    pageDesc:
      '使用节点编排剧情并导出标准 Ren’Py 脚本的 C++20 Windows 原生视觉小说编辑器。',
    skipToContent: '跳至正文',
    navAriaLabel: '主导航',
    homeAriaLabel: 'RenNode Studio 首页',
    langSelectAria: '选择语言',
    menuToggleAria: '打开菜单',
    navProduct: '产品说明',
    navCases: '使用案例',
    navCasesBadge: '筹备中',
    navCasesTip: '使用案例暂未开放',
    navDownload: '下载',
    navPricing: '价格',
    navManual: '使用指南',
    navTerms: '服务条款',
    navPrivacy: '隐私政策',

    heroTitle: '导出纯净 Ren’Py 的节点编辑器。',
    heroLead:
      '在 C++20 原生 Windows 编辑器中可视化编辑对白、舞台站位与 GUI 布局。',
    heroDownloadBtn: '下载 Windows 安装包',
    heroExploreBtn: '查看已实现功能',
    heroMeta: 'Windows 10/11 (64-bit), {size}, 免费 v{version} (安装时引导连接 GitHub Ren’Py SDK)',
    heroGraphAria: '节点流程图示例',
    heroGraphLabel: '第 1 章节点流程',
    heroGraphCount: '4 个节点',
    nodeSceneTitle: '切换背景：放学后的教室',
    nodeShowTitle: '角色站位：舞台中央',
    nodeDialogueTitle: '对白与行内标签补全',
    nodeChoiceTitle: '分支选项跳转',
    heroCodeLabel: '实时编译输出',
    heroCodeDialogue: 'e "放学后有{b}时间{/b}吗？"',
    heroCodeChoice: 'menu:\n  "一起留下":\n    jump rooftop',
    heroCodeHint: 'UTF-8 | Ren’Py 8.3~8.6 | 支持 24 种节点 | 已保存',
    nodeReadoutScene: '舞台：dissolve 转场生效 | 代码医生警告 0 项',
    nodeReadoutShow: '舞台：居中站位，滚轮缩放 1.00x | 代码医生警告 0 项',
    nodeReadoutDialogue: '行内标签：@ / # 补全已应用 ({b} 标签) | 代码医生 0 项',
    nodeReadoutChoice: '分支目标：label rooftop 校验通过 | 代码医生警告 0 项',

    screensTitle: '实际工作界面预览',
    screensLead:
      '在一个原生窗口中完成节点编排、角色舞台站位、代码医生诊断与 GUI 预设编辑。',
    screensDisclaimer: '此为开发中画面，正式发布版本可能会有所调整。',
    screensTablistAria: '选择应用界面',
    screenTabNodes: '节点编辑器',
    screenTabStage: '角色站位',
    screenTabDoctor: '代码医生',
    screenTabGui: 'GUI 预设',
    screenAltNodes: 'RenNode Studio 节点编辑器界面',
    screenAltStage: 'RenNode Studio 角色舞台拖拽定位界面',
    screenAltDoctor: 'RenNode Studio 代码医生诊断面板界面',
    screenAltGui: 'RenNode Studio 标题界面 GUI 预设编辑器',

    workflowTitle: '手写脚本与节点编辑的对比',
    workflowLead:
      '告别盲目猜测坐标数值与排查缩进错误，用实时舞台和可视化节点完成创作。',
    workflowTablistAria: '工作方式对比',
    workflowTabManual: '手写 .rpy 脚本',
    workflowTabRenNode: 'RenNode Studio',
    workflowManualCol1Title: '手动维护缩进与跳转标签',
    workflowManualCol1Body:
      '缩进错误或失效的 jump 目标往往要等到实际运行游戏时才能发现。',
    workflowManualCol2Title: '反复猜测角色坐标与缩放',
    workflowManualCol2Body:
      '每次调整 xpos、ypos 或 zoom 数值后，都需要重新启动游戏预览效果。',
    workflowManualCol3Title: '手动输入文本演出标签',
    workflowManualCol3Body:
      '花括号标签未闭合或角色变量拼写错误在纯文本编辑时难以及时察觉。',
    workflowManualCol4Title: '手写界面布局代码',
    workflowManualCol4Body:
      '标题界面、存档槽位与快捷菜单需要直接修改 screens.rpy 坐标代码。',

    workflowStudioCol1Title: '节点与源码双向自动同步',
    workflowStudioCol1Body:
      '支持 24 种节点导出分章 .rpy，手动修改的代码也可重新解析回节点。',
    workflowStudioCol2Title: '舞台拖拽定位与滚轮缩放',
    workflowStudioCol2Body:
      '在预览画面中直接拖动角色位置，并通过控制点或鼠标滚轮调节缩放比例。',
    workflowStudioCol3Title: '行内标签补全与代码医生',
    workflowStudioCol3Body:
      '输入 @ 或 # 触发标签候选，代码医生自动高亮语法、文本与名称拼写问题。',
    workflowStudioCol4Title: '无代码 GUI 预设编辑器',
    workflowStudioCol4Body:
      '使用对齐参考线排布界面元素、指定系统字体并导出预设 (.zip) 压缩包。',

    productTitle: '已实现功能与后续规划',
    productLead:
      '依据产品策划清单，清晰区分当前 V1.0 已完成功能与后续版本规划项目。',
    featureFilterAria: '功能状态筛选',
    filterAll: '全部项目',
    filterDone: '已实现',
    filterPlanned: '计划实现',
    groupDoneHeading: '当前已实现 (V1.0 核心编辑器)',
    groupDoneNote: '当前安装包中即可直接运行体验的功能。',
    groupPlannedHeading: '计划实现 (V1.0 剩余项, V2.0)',
    groupPlannedNote: '产品路线图中后续开发的功能模块。',
    statusDone: '已实现',
    statusPlanned: '计划中',
    statusInProgress: '开发中',

    feat1Title: '节点与标准 .rpy 双向转换',
    feat1Desc:
      '将 24 种节点编译为分章 .rpy 文件，并支持将手写代码反向解析为节点且保留高级 Python 代码块。',
    feat2Title: '实时预览与舞台拖拽布局',
    feat2Desc:
      '在舞台中拖拽调整角色位置与滚轮缩放，并支持多轨音频、视频及 GIF/WebP/APNG 动图播放。',
    feat3Title: '行内标签补全与代码医生',
    feat3Desc:
      '输入 @ 或 # 自动补全演出标签，并由代码医生高亮语法、对白与命名错误以供修复、暂缓或忽略。',
    feat4Title: '无代码 GUI 预设编辑器',
    feat4Desc:
      '可视化编辑标题、对话、菜单、存档与设置界面，支持参考线对齐、系统字体切换与预设 (.zip) 导出。',
    feat5Title: '免费导入纯文本 .rpy 与防反编译拦截',
    feat5Desc:
      '免费将未编译 .rpy 项目转为节点，并在导入阶段自动拦截 .exe、.rpa、无源码 .rpyc 及反编译产物。',
    feat6Title: '不内置 Ren’Py SDK 的安全联网与本地打包',
    feat6Desc:
      '经 SHA-256 校验连接 GitHub 官方 SDK，支持 Win/Mac/Linux/Web/Android 本地构建与 5 语种教程。',

    plan1Title: 'Creator Edition 商业制作工具',
    plan1Desc:
      '计划推出基于术语表的多语言 .csv/.xlsx 管理器、标签化试玩版/DLC 打包器与 Steam 成就节点。',
    plan2Title: '云同步与实时多人协作 (V2.0)',
    plan2Desc:
      '计划构建 Yjs CRDT 协同编辑、实时光标与 Soft Lock 提示、云端自动保存及服务器云端打包。',
    plan3Title: '隐私优先的本地 AI 助手 (V2.0)',
    plan3Desc:
      '计划新增不上传剧本原文的 Zero-Text 统计与轻量本地模型提供的术语质检和演出建议。',
    plan4Title: '归档加密与素材商店 (V2.0)',
    plan4Desc:
      '计划实现 Pro 以上流加密打包、0 上架费全球素材商店（严禁涉性内容）、信封加密与自带媒体预览器。',

    pricingTitle: '基础版免费，付费版本一次买断永久有效',
    pricingLead:
      '核心编辑器免费使用。付费版采用一次性买断永久授权；Pro 及以上版本可选购云端订阅，使用实时团队协作。',
    pricingNotice:
      '当前原型页面暂未开放支付结账。免费版会附加水印且不可商用，商业发行需使用付费版本。',

    tierFreeName: 'Free',
    tierFreePrice: '₩0 / 免费',
    tierFreeCycle: '永久免费，不可商用（仅限非商业用途）',
    tierFreeItem1: '完整 V1.0 核心节点与 GUI 编辑器',
    tierFreeItem2: '纯文本 .rpy 免费导入与本地打包',
    tierFreeItem3: '5 种界面语言与官方教学项目',
    tierFreeItem4: '标题画面附带水印，不可用于商业发行',
    tierFreeCta: '免费下载',

    tierProName: 'Pro',
    tierProPrice: '₩15,000 ~ ₩19,000 (~$11~$14)',
    tierProCycle: '一次付费永久生效，允许商用',
    tierProItem1: '包含 Free 版全部 V1.0 核心功能',
    tierProItem2: '完全移除水印，允许商业发行',
    tierProItem3: '自定义归档流加密打包 (On/Off)',
    tierProItem4: '实时团队协作（订阅云端方案后可创建团队并邀请）',
    tierProCta: '支付功能开发中',

    tierCreatorName: 'Creator Edition',
    tierCreatorPrice: '₩29,000 ~ ₩35,000 (~$21~$25)',
    tierCreatorCycle: '一次付费永久生效，允许商用',
    tierCreatorItem1: '包含 Pro 全部功能（无水印，允许商用）',
    tierCreatorItem2: '多语言本地化管理器 (.csv/.xlsx)',
    tierCreatorItem3: '一键多平台构建与试玩版/DLC 分包',
    tierCreatorItem4: 'Steam SDK 成就联动与 V2.0 本地 AI 助手',
    tierCreatorCta: '支付功能开发中',

    cloudSubHeading: '可选云端协作订阅服务（限 Pro / Creator）',
    cloudSubLead:
      '独立于软件买断授权，仅需团队房主按月订阅。云端存储与实时协作自 v1.1 起提供，受邀成员使用免费版也可加入。云端打包与支付功能仍在准备中。',
    cloudTableWrapAria: '可选云端订阅方案表',
    cloudColPlan: '订阅方案',
    cloudColPrice: '预计价格（年付享 2 个月免费）',
    cloudColStorage: '云存储空间',
    cloudColSeats: '同时协作人数',
    cloudColBuild: '云端构建次数',
    cloudColState: '当前状态',
    cloudBasicPrice: '月付 ₩5,900 ($4.99)',
    cloudBasicStorage: '20 GB',
    cloudBasicSeats: '最多 2 人',
    cloudBasicBuild: '每月 20 次，计划中（本地无限）',
    cloudTeamPrice: '月付 ₩12,900 ($9.99)',
    cloudTeamStorage: '60 GB',
    cloudTeamSeats: '最多 5 人（仅房主订阅）',
    cloudTeamBuild: '每月 60 次，计划中（本地无限）',

    downloadTitle: '立即下载 Windows 安装包',
    downloadLead:
      'RenNode Studio 不内置 Ren’Py SDK，可在安装引导或软件设置中通过 SHA-256 校验连接 GitHub 官方 SDK。',
    downloadBtn: '下载 {file}',
    specHeading: '安装包校验信息',
    specLabelFile: '安装文件',
    specLabelVersion: '版本与体积',
    specValueVersion: '{version} ({size})',
    specLabelOs: '支持系统',
    specValueOs: 'Windows 10 / 11 (64-bit)',
    specLabelEngine: '原生技术栈',
    specValueEngine: 'C++20, Win32, Direct2D (零外部依赖)',
    specLabelLangs: '支持语言',
    specValueLangs: '한국어, English, 日本語, 简体中文, 繁體中文',
    specLabelSha: 'SHA-256',
    copyShaBtn: '复制',
    copyShaDone: '已复制 SHA-256 校验值。',
    copyShaFail: '无法访问剪贴板，请手动选中校验值后按 Ctrl+C 复制。',

    footerLangsAria: '支持语言快速切换',
    footerNote:
      'RenNode Studio 产品原型展示页。当前仅提供免费 V1.0 原生编辑器安装包下载，暂未开放付费结账。',
    footerContact: '联系我们',
    footerSdkNote:
      '软件本身不包含 Ren’Py SDK，需由用户确认后从 GitHub 官方发布源下载配置。',
  },

  'zh-Hant': {
    htmlLang: 'zh-Hant',
    pageTitle: 'RenNode Studio - 原生視覺小說製作編輯器',
    pageDesc:
      '以節點編排劇情並匯出標準 Ren’Py 腳本的 C++20 Windows 原生視覺小說編輯器。',
    skipToContent: '跳至主要內容',
    navAriaLabel: '主選單',
    homeAriaLabel: 'RenNode Studio 首頁',
    langSelectAria: '選擇語言',
    menuToggleAria: '開啟選單',
    navProduct: '產品說明',
    navCases: '使用案例',
    navCasesBadge: '籌備中',
    navCasesTip: '使用案例尚未開放',
    navDownload: '下載',
    navPricing: '方案價格',
    navManual: '使用指南',
    navTerms: '服務條款',
    navPrivacy: '隱私權政策',

    heroTitle: '匯出純淨 Ren’Py 的節點編輯器。',
    heroLead:
      '在 C++20 原生 Windows 編輯器中視覺化編輯對白、舞台站位與 GUI 配置。',
    heroDownloadBtn: '下載 Windows 安裝檔',
    heroExploreBtn: '檢視已實作功能',
    heroMeta: 'Windows 10/11 (64-bit), {size}, 免費 v{version} (安裝時引導連線 GitHub Ren’Py SDK)',
    heroGraphAria: '節點流程圖範例',
    heroGraphLabel: '第 1 章節點流程',
    heroGraphCount: '4 個節點',
    nodeSceneTitle: '切換背景：放學後的教室',
    nodeShowTitle: '角色站位：舞台中央',
    nodeDialogueTitle: '對白與行內標籤補全',
    nodeChoiceTitle: '分支選項跳轉',
    heroCodeLabel: '即時編譯輸出',
    heroCodeDialogue: 'e "放學後有{b}空{/b}嗎？"',
    heroCodeChoice: 'menu:\n  "一起留下":\n    jump rooftop',
    heroCodeHint: 'UTF-8 | Ren’Py 8.3~8.6 | 支援 24 種節點 | 已儲存',
    nodeReadoutScene: '舞台：dissolve 轉場生效 | 程式碼醫生警告 0 項',
    nodeReadoutShow: '舞台：置中站位，滾輪縮放 1.00x | 程式碼醫生警告 0 項',
    nodeReadoutDialogue: '行內標籤：@ / # 補全已套用 ({b} 標籤) | 程式碼醫生 0 項',
    nodeReadoutChoice: '分支目標：label rooftop 驗證通過 | 程式碼醫生警告 0 項',

    screensTitle: '實際工作畫面預覽',
    screensLead:
      '在單一原生視窗中整合節點編排、角色舞台配置、程式碼醫生診斷與 GUI 預設編輯器。',
    screensDisclaimer: '此為開發中圖片，實際正式版推出時可能會有所變更。',
    screensTablistAria: '選擇應用程式畫面',
    screenTabNodes: '節點編輯器',
    screenTabStage: '角色配置',
    screenTabDoctor: '程式碼醫生',
    screenTabGui: 'GUI 預設',
    screenAltNodes: 'RenNode Studio 節點編輯器畫面',
    screenAltStage: 'RenNode Studio 角色舞台拖曳配置畫面',
    screenAltDoctor: 'RenNode Studio 程式碼醫生診斷面板畫面',
    screenAltGui: 'RenNode Studio 標題畫面 GUI 預設編輯器',

    workflowTitle: '手寫腳本與節點編輯的差異',
    workflowLead:
      '不必再盲猜座標數值與反覆排查縮排錯誤，透過即時舞台與結構化節點完成創作。',
    workflowTablistAria: '工作方式比較',
    workflowTabManual: '手寫 .rpy 腳本',
    workflowTabRenNode: 'RenNode Studio',
    workflowManualCol1Title: '手動維護縮排與跳轉標籤',
    workflowManualCol1Body:
      '縮排錯誤或失效的 jump 目標，往往要等到實際啟動遊戲測試時才會暴露。',
    workflowManualCol2Title: '反覆猜測角色座標與縮放',
    workflowManualCol2Body:
      '每次修改 xpos、ypos 或 zoom 數值，都必須重新啟動遊戲確認畫面位置。',
    workflowManualCol3Title: '手動輸入文字演出標籤',
    workflowManualCol3Body:
      '大括號標籤未閉合或角色變數拼錯，在純文字編輯時很難即時發現。',
    workflowManualCol4Title: '手寫介面版面程式碼',
    workflowManualCol4Body:
      '標題畫面、存檔格與快捷選單都必須直接修改 screens.rpy 內的座標程式。',

    workflowStudioCol1Title: '節點與原始碼雙向自動同步',
    workflowStudioCol1Body:
      '支援 24 種節點匯出分章 .rpy，手動修改的程式碼也能重新解析回節點。',
    workflowStudioCol2Title: '舞台拖曳定位與滾輪縮放',
    workflowStudioCol2Body:
      '直接在預覽舞台上拖曳角色位置，並透過右上角控制點或滾輪微調倍率。',
    workflowStudioCol3Title: '行內標籤補全與程式碼醫生',
    workflowStudioCol3Body:
      '輸入 @ 或 # 顯示可用標籤清單，程式碼醫生會高亮度標示語法與名稱拼寫錯誤。',
    workflowStudioCol4Title: '無程式碼 GUI 預設編輯器',
    workflowStudioCol4Body:
      '利用對齊輔助線配置介面元件、套用系統字型並匯出預設 (.zip) 壓縮包。',

    productTitle: '目前已實作功能與未來規劃',
    productLead:
      '依據企劃檢核清單，清楚區分目前已完成實作的 V1.0 功能與後續開發藍圖。',
    featureFilterAria: '功能狀態篩選',
    filterAll: '全部項目',
    filterDone: '已實作',
    filterPlanned: '規劃實作',
    groupDoneHeading: '目前已實作 (V1.0 核心編輯器)',
    groupDoneNote: '目前安裝檔內即可直接執行使用的功能。',
    groupPlannedHeading: '未來將實作 (V1.0 剩餘項, V2.0)',
    groupPlannedNote: '產品藍圖中規劃於後續版本加入的功能。',
    statusDone: '已實作',
    statusPlanned: '規劃中',
    statusInProgress: '開發中',

    feat1Title: '節點與標準 .rpy 雙向轉換',
    feat1Desc:
      '將 24 種節點編譯為分章 .rpy 檔案，並支援將手寫程式碼反向解析為節點且保留進階 Python 區塊。',
    feat2Title: '即時預覽與舞台拖曳配置',
    feat2Desc:
      '在舞台中拖曳調整角色位置與滾輪縮放，並支援多音軌、影片及 GIF/WebP/APNG 動態圖片播放。',
    feat3Title: '行內標籤補全與程式碼醫生',
    feat3Desc:
      '輸入 @ 或 # 自動補全演出標籤，並由程式碼醫生標示語法、對白與命名錯誤供修正、暫緩或忽略。',
    feat4Title: '無程式碼 GUI 預設編輯器',
    feat4Desc:
      '視覺化調整標題、對話、選單、存檔與設定畫面，支援輔助線對齊、系統字型套用與預設 (.zip) 匯出。',
    feat5Title: '免費匯入純文字 .rpy 與防反編譯阻擋',
    feat5Desc:
      '免費將未編譯 .rpy 專案轉為節點，並在匯入時自動阻擋 .exe、.rpa、無原始碼 .rpyc 與反編譯產物。',
    feat6Title: '不內建 Ren’Py SDK 的安全連線與本機建置',
    feat6Desc:
      '經 SHA-256 驗證連線 GitHub 官方 SDK，支援 Win/Mac/Linux/Web/Android 本機建置與 5 語系教學。',

    plan1Title: 'Creator Edition 實務製作工具',
    plan1Desc:
      '預計實作基於詞彙表的多語系 .csv/.xlsx 管理器、標籤化體驗版/DLC 打包器與 Steam 成就節點。',
    plan2Title: '雲端儲存與即時多人協作 (V2.0)',
    plan2Desc:
      '預計建置 Yjs CRDT 同步編輯、即時游標與 Soft Lock 標示、雲端自動存檔及伺服器雲端打包。',
    plan3Title: '隱私無虞的本機 AI 助手 (V2.0)',
    plan3Desc:
      '預計新增不外傳劇本原文的 Zero-Text 統計與輕量本機模型提供的用語質檢及演出建議。',
    plan4Title: '檔案加密與素材商店 (V2.0)',
    plan4Desc:
      '預計實作 Pro 以上串流加密打包、0 上架費全球素材商店（嚴禁性元素）、信封加密與內建媒體檢視器。',

    pricingTitle: '基本免費，付費方案一次買斷永久適用',
    pricingLead:
      '核心編輯器免費提供。付費版本僅需單次付款即可永久使用；Pro 以上版本可選購雲端訂閱，使用即時團隊協作。',
    pricingNotice:
      '目前原型階段尚未開放付款結帳。免費版會加入浮水印且不可商用，商業發行需使用付費方案。',

    tierFreeName: 'Free',
    tierFreePrice: '₩0 / 免費',
    tierFreeCycle: '永久免費，不可商用（僅限非商業用途）',
    tierFreeItem1: '完整 V1.0 核心節點與 GUI 編輯器',
    tierFreeItem2: '純文字 .rpy 免費匯入與本機平台建置',
    tierFreeItem3: '5 種介面語言與官方教學專案',
    tierFreeItem4: '標題畫面附帶浮水印，不可用於商業發行',
    tierFreeCta: '免費下載',

    tierProName: 'Pro',
    tierProPrice: '₩15,000 ~ ₩19,000 (~$11~$14)',
    tierProCycle: '單次付款永久適用，允許商用',
    tierProItem1: '包含 Free 版所有 V1.0 核心功能',
    tierProItem2: '完全移除浮水印，允許商業發行',
    tierProItem3: '自訂檔案串流加密打包 (On/Off)',
    tierProItem4: '即時團隊協作（訂閱雲端方案後可建立團隊並邀請）',
    tierProCta: '付款功能開發中',

    tierCreatorName: 'Creator Edition',
    tierCreatorPrice: '₩29,000 ~ ₩35,000 (~$21~$25)',
    tierCreatorCycle: '單次付款永久適用，允許商用',
    tierCreatorItem1: '包含 Pro 全部功能（無浮水印，允許商用）',
    tierCreatorItem2: '多語系在地化管理器 (.csv/.xlsx)',
    tierCreatorItem3: '一鍵多平台建置與體驗版/DLC 分包',
    tierCreatorItem4: 'Steam SDK 成就連動與 V2.0 本機 AI 助手',
    tierCreatorCta: '付款功能開發中',

    cloudSubHeading: '選購型雲端協作訂閱服務（Pro / Creator 專用）',
    cloudSubLead:
      '獨立於軟體永久買斷授權之外，僅需團隊房主按月訂閱。雲端儲存與即時協作自 v1.1 起提供，受邀成員使用免費版亦可加入。雲端建置與付款功能仍在準備中。',
    cloudTableWrapAria: '選購雲端訂閱方案表',
    cloudColPlan: '訂閱方案',
    cloudColPrice: '預計價格（年繳享 2 個月免費）',
    cloudColStorage: '雲端容量',
    cloudColSeats: '同時協作人數',
    cloudColBuild: '雲端建置次數',
    cloudColState: '開發狀態',
    cloudBasicPrice: '每月 ₩5,900 ($4.99)',
    cloudBasicStorage: '20 GB',
    cloudBasicSeats: '最多 2 人',
    cloudBasicBuild: '每月 20 次，規劃中（本機無限制）',
    cloudTeamPrice: '每月 ₩12,900 ($9.99)',
    cloudTeamStorage: '60 GB',
    cloudTeamSeats: '最多 5 人（僅房主訂閱）',
    cloudTeamBuild: '每月 60 次，規劃中（本機無限制）',

    downloadTitle: '立即下載 Windows 安裝檔',
    downloadLead:
      'RenNode Studio 不內建 Ren’Py SDK，可在安裝導引或應用程式設定中透過 SHA-256 驗證連線 GitHub 官方 SDK。',
    downloadBtn: '下載 {file}',
    specHeading: '安裝檔驗證資訊',
    specLabelFile: '安裝檔案',
    specLabelVersion: '版本與大小',
    specValueVersion: '{version} ({size})',
    specLabelOs: '支援作業系統',
    specValueOs: 'Windows 10 / 11 (64-bit)',
    specLabelEngine: '原生技術架構',
    specValueEngine: 'C++20, Win32, Direct2D (零外部相依)',
    specLabelLangs: '支援語言',
    specValueLangs: '한국어, English, 日本語, 简体中文, 繁體中文',
    specLabelSha: 'SHA-256',
    copyShaBtn: '複製',
    copyShaDone: '已複製 SHA-256 雜湊值。',
    copyShaFail: '無法存取剪貼簿，請手動選取雜湊值後按 Ctrl+C 複製。',

    footerLangsAria: '支援語言快速切換',
    footerNote:
      'RenNode Studio 產品原型展示頁面。目前僅釋出免費 V1.0 原生編輯器安裝檔，尚未開放付費結帳。',
    footerContact: '聯絡我們',
    footerSdkNote:
      '軟體本身不含 Ren’Py SDK，將依使用者確認後從 GitHub 官方發布頁面下載設定。',
  },
};
