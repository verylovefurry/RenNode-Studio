import type { AppLang } from './data/translations';

export interface UserLicense {
  licenseKey: string;
  planCode: 'pro' | 'creator';
  status: 'active' | 'revoked';
  issuedAt: string;
}

export interface AuthUser {
  id: number;
  username: string;
  nickname: string | null;
  maskedEmail: string;
  role: 'user' | 'admin';
  planCode: 'free' | 'pro' | 'creator';
  cloudAddon: string;
  planPurchasedAt: string | null;
  mustChangePassword: boolean;
  license: UserLicense | null;
  licenseCert: string | null;
  createdAt: string;
}

type ModalView = 'login' | 'register' | 'find-id' | 'reset-pw' | 'account';

interface AuthCopy {
  navLogin: string;
  close: string;
  tabLogin: string;
  tabRegister: string;
  titleLogin: string;
  titleRegister: string;
  titleFindId: string;
  titleResetPw: string;
  titleAccount: string;
  labelIdentifier: string;
  labelUsername: string;
  labelNickname: string;
  labelSignupNickname: string;
  btnCheckNickname: string;
  nicknameRequired: string;
  nicknameCheckRequired: string;
  nicknameAvailable: string;
  nicknameTaken: string;
  btnSaveNickname: string;
  rowNickname: string;
  rowUsername: string;
  rowEmail: string;
  licenseHeading: string;
  rowEdition: string;
  rowStatus: string;
  rowIssued: string;
  licenseActive: string;
  licenseFree: string;
  cloudHeading: string;
  rowCloudPlan: string;
  rowAllowance: string;
  rowUsage: string;
  cloudNone: string;
  cloudAdmin: string;
  cloudAllowance: string;
  cloudUsage: string;
  cloudLoading: string;
  cloudLoadFailed: string;
  cloudNoneNote: string;
  labelEmail: string;
  labelCode: string;
  labelPassword: string;
  labelPasswordConfirm: string;
  labelCurrentPassword: string;
  labelNewPassword: string;
  btnSendCode: string;
  btnLogin: string;
  btnRegister: string;
  btnFindId: string;
  btnResetPw: string;
  btnChangePw: string;
  btnLogout: string;
  btnCopyKey: string;
  btnCopied: string;
  btnBackToLogin: string;
  linkFindId: string;
  linkResetPw: string;
  planFree: string;
  planPro: string;
  planCreator: string;
  licenseLabel: string;
  noLicense: string;
  mustChangeNotice: string;
  pwMismatch: string;
  ownedPlanBadge: string;
  adminHeading: string;
  adminTargetUser: string;
  adminGrantBtn: string;
  refreshBtn: string;
  termsAgreeLabel: string;
  termsServiceLink: string;
  termsPrivacyLink: string;
  termsRequiredError: string;
}

const COPY: Record<AppLang, AuthCopy> = {
  ko: {
    navLogin: '로그인',
    close: '닫기',
    tabLogin: '로그인',
    tabRegister: '회원가입',
    titleLogin: 'RenNode 계정 로그인',
    titleRegister: '회원가입',
    titleFindId: '아이디 찾기',
    titleResetPw: '비밀번호 찾기',
    titleAccount: '내 계정 및 라이선스',
    labelIdentifier: '아이디 또는 이메일',
    labelUsername: '아이디 (영문 소문자·숫자·_·-, 4~24자)',
    labelNickname: '닉네임 (선택, 최대 20자, 중복 불가)',
    labelSignupNickname: '닉네임 (최대 20자, 중복 불가)',
    btnCheckNickname: '중복 확인',
    nicknameRequired: '닉네임을 입력해 주세요.',
    nicknameCheckRequired: '닉네임 중복 확인을 해 주세요.',
    nicknameAvailable: '사용할 수 있는 닉네임입니다.',
    nicknameTaken: '이미 사용 중인 닉네임입니다.',
    btnSaveNickname: '닉네임 저장',
    rowNickname: '닉네임',
    rowUsername: '아이디',
    rowEmail: '이메일',
    licenseHeading: '에디터 라이선스',
    rowEdition: '에디션',
    rowStatus: '상태',
    rowIssued: '발급일',
    licenseActive: '활성 · 게임 내보내기 시 워터마크 해제',
    licenseFree: 'Free 플랜 · 게임 내보내기 시 타이틀 워터마크 포함',
    cloudHeading: '클라우드 구독 서비스',
    rowCloudPlan: '플랜',
    rowAllowance: '제공량',
    rowUsage: '사용량',
    cloudNone: '구독 안 함',
    cloudAdmin: 'Cloud Team (관리자 권한)',
    cloudAllowance: '저장 공간 {storage} · 참여 인원 최대 {members}명',
    cloudUsage: '{used} / {max} 사용 · 방장 프로젝트 {owned}개 · 참여 {joined}개',
    cloudLoading: '사용량을 불러오는 중입니다...',
    cloudLoadFailed: '사용량을 불러오지 못했습니다.',
    cloudNoneNote: 'Pro 이상 에디션에서 월간 애드온으로 구독할 수 있습니다. 초대받은 팀원은 플랜 없이 참여할 수 있습니다.',
    labelEmail: '이메일 주소',
    labelCode: '이메일 인증번호 (6자리)',
    labelPassword: '비밀번호 (8자 이상)',
    labelPasswordConfirm: '비밀번호 확인',
    labelCurrentPassword: '현재 비밀번호',
    labelNewPassword: '새 비밀번호 (8자 이상)',
    btnSendCode: '인증번호 발송',
    btnLogin: '로그인',
    btnRegister: '가입 완료',
    btnFindId: '이메일로 아이디 발송',
    btnResetPw: '임시 비밀번호 발송',
    btnChangePw: '비밀번호 변경',
    btnLogout: '로그아웃',
    btnCopyKey: '복사',
    btnCopied: '복사됨',
    btnBackToLogin: '로그인으로 돌아가기',
    linkFindId: '아이디 찾기',
    linkResetPw: '비밀번호 찾기',
    planFree: 'Free (비상업 전용)',
    planPro: 'Pro (영구 라이선스)',
    planCreator: 'Creator Edition (영구 라이선스)',
    licenseLabel: '고유 라이선스 키',
    noLicense: '아직 부여된 유료 라이선스가 없습니다. (Free 플랜 사용 중)',
    mustChangeNotice: '임시 비밀번호로 로그인했습니다. 보안을 위해 아래에서 새 비밀번호로 변경해 주세요.',
    pwMismatch: '비밀번호 확인이 일치하지 않습니다.',
    ownedPlanBadge: '보유 중인 플랜',
    adminHeading: '관리자: 테스트 플랜·라이선스 부여',
    adminTargetUser: '대상 아이디',
    adminGrantBtn: '플랜 부여',
    refreshBtn: '상태 새로고침',
    termsAgreeLabel: '가입 전 아래 필수 약관을 확인하고 동의합니다.',
    termsServiceLink: '서비스 이용약관',
    termsPrivacyLink: '개인정보 처리방침',
    termsRequiredError: '서비스 이용약관 및 개인정보 처리방침에 동의해 주세요.',
  },
  en: {
    navLogin: 'Sign in',
    close: 'Close',
    tabLogin: 'Sign in',
    tabRegister: 'Sign up',
    titleLogin: 'Sign in to RenNode',
    titleRegister: 'Create account',
    titleFindId: 'Find username',
    titleResetPw: 'Reset password',
    titleAccount: 'Account & License',
    labelIdentifier: 'Username or email',
    labelUsername: 'Username (a-z, 0-9, _, -, 4–24 chars)',
    labelNickname: 'Nickname (optional, up to 20 chars, unique)',
    labelSignupNickname: 'Nickname (up to 20 chars, unique)',
    btnCheckNickname: 'Check',
    nicknameRequired: 'Enter a nickname.',
    nicknameCheckRequired: 'Check that the nickname is available first.',
    nicknameAvailable: 'This nickname is available.',
    nicknameTaken: 'This nickname is already taken.',
    btnSaveNickname: 'Save nickname',
    rowNickname: 'Nickname',
    rowUsername: 'User ID',
    rowEmail: 'Email',
    licenseHeading: 'Editor license',
    rowEdition: 'Edition',
    rowStatus: 'Status',
    rowIssued: 'Issued',
    licenseActive: 'Active · no watermark on exported games',
    licenseFree: 'Free plan · exported games include a title watermark',
    cloudHeading: 'Cloud subscription',
    rowCloudPlan: 'Plan',
    rowAllowance: 'Allowance',
    rowUsage: 'Usage',
    cloudNone: 'Not subscribed',
    cloudAdmin: 'Cloud Team (admin)',
    cloudAllowance: '{storage} storage · up to {members} members',
    cloudUsage: '{used} / {max} used · {owned} hosted · {joined} joined',
    cloudLoading: 'Loading usage...',
    cloudLoadFailed: 'Could not load usage.',
    cloudNoneNote: 'Available as a monthly add-on for Pro or higher. Invited teammates can join without a plan.',
    labelEmail: 'Email address',
    labelCode: 'Verification code (6 digits)',
    labelPassword: 'Password (8+ chars)',
    labelPasswordConfirm: 'Confirm password',
    labelCurrentPassword: 'Current password',
    labelNewPassword: 'New password (8+ chars)',
    btnSendCode: 'Send code',
    btnLogin: 'Sign in',
    btnRegister: 'Create account',
    btnFindId: 'Email my username',
    btnResetPw: 'Send temporary password',
    btnChangePw: 'Change password',
    btnLogout: 'Sign out',
    btnCopyKey: 'Copy',
    btnCopied: 'Copied',
    btnBackToLogin: 'Back to sign in',
    linkFindId: 'Forgot username?',
    linkResetPw: 'Forgot password?',
    planFree: 'Free (Non-commercial)',
    planPro: 'Pro (Perpetual License)',
    planCreator: 'Creator Edition (Perpetual License)',
    licenseLabel: 'Unique License Key',
    noLicense: 'No paid license assigned yet (Free plan).',
    mustChangeNotice: 'You signed in with a temporary password. Please change your password below.',
    pwMismatch: 'Passwords do not match.',
    ownedPlanBadge: 'Active Plan',
    adminHeading: 'Admin: Grant Test Plan & License',
    adminTargetUser: 'Target username',
    adminGrantBtn: 'Grant plan',
    refreshBtn: 'Refresh',
    termsAgreeLabel: 'I have read and agree to the required policies:',
    termsServiceLink: 'Terms of Service',
    termsPrivacyLink: 'Privacy Policy',
    termsRequiredError: 'Please agree to the Terms of Service and Privacy Policy.',
  },
  ja: {
    navLogin: 'ログイン',
    close: '閉じる',
    tabLogin: 'ログイン',
    tabRegister: '新規登録',
    titleLogin: 'RenNode ログイン',
    titleRegister: '新規登録',
    titleFindId: 'IDを探す',
    titleResetPw: 'パスワード再設定',
    titleAccount: 'アカウントとライセンス',
    labelIdentifier: 'ID またはメールアドレス',
    labelUsername: 'ID（英小文字・数字・_・-、4〜24文字）',
    labelNickname: 'ニックネーム（任意、最大20文字、重複不可）',
    labelSignupNickname: 'ニックネーム（最大20文字、重複不可）',
    btnCheckNickname: '重複確認',
    nicknameRequired: 'ニックネームを入力してください。',
    nicknameCheckRequired: 'ニックネームの重複確認をしてください。',
    nicknameAvailable: 'このニックネームは使用できます。',
    nicknameTaken: 'このニックネームは既に使われています。',
    btnSaveNickname: 'ニックネームを保存',
    rowNickname: 'ニックネーム',
    rowUsername: 'ID',
    rowEmail: 'メール',
    licenseHeading: 'エディターライセンス',
    rowEdition: 'エディション',
    rowStatus: '状態',
    rowIssued: '発行日',
    licenseActive: '有効・書き出したゲームに透かしなし',
    licenseFree: 'Freeプラン・書き出したゲームにタイトル透かしあり',
    cloudHeading: 'クラウドサブスクリプション',
    rowCloudPlan: 'プラン',
    rowAllowance: '提供量',
    rowUsage: '使用量',
    cloudNone: '未契約',
    cloudAdmin: 'Cloud Team（管理者権限）',
    cloudAllowance: 'ストレージ {storage}・参加人数 最大{members}人',
    cloudUsage: '{used} / {max} 使用・ホスト {owned}件・参加 {joined}件',
    cloudLoading: '使用量を読み込んでいます...',
    cloudLoadFailed: '使用量を読み込めませんでした。',
    cloudNoneNote: 'Pro以上のエディションで月額オプションとして契約できます。招待されたメンバーはプランなしで参加できます。',
    labelEmail: 'メールアドレス',
    labelCode: '認証コード（6桁）',
    labelPassword: 'パスワード（8文字以上）',
    labelPasswordConfirm: 'パスワード確認',
    labelCurrentPassword: '現在のパスワード',
    labelNewPassword: '新しいパスワード（8文字以上）',
    btnSendCode: '認証コード送信',
    btnLogin: 'ログイン',
    btnRegister: '登録完了',
    btnFindId: 'メールでIDを受け取る',
    btnResetPw: '仮パスワードを送信',
    btnChangePw: 'パスワード変更',
    btnLogout: 'ログアウト',
    btnCopyKey: 'コピー',
    btnCopied: 'コピー済',
    btnBackToLogin: 'ログインに戻る',
    linkFindId: 'IDを忘れた方',
    linkResetPw: 'パスワードを忘れた方',
    planFree: 'Free（非商用専用）',
    planPro: 'Pro（永続ライセンス）',
    planCreator: 'Creator Edition（永続ライセンス）',
    licenseLabel: '固有ライセンスキー',
    noLicense: '有料ライセンスはまだ付与されていません（Freeプラン）。',
    mustChangeNotice: '仮パスワードでログインしています。新しいパスワードに変更してください。',
    pwMismatch: 'パスワードが一致しません。',
    ownedPlanBadge: '利用中のプラン',
    adminHeading: '管理者: テストプラン・ライセンス付与',
    adminTargetUser: '対象ID',
    adminGrantBtn: '付与する',
    refreshBtn: '更新',
    termsAgreeLabel: '登録前に以下の必須規約を確認のうえ同意します。',
    termsServiceLink: '利用規約',
    termsPrivacyLink: 'プライバシーポリシー',
    termsRequiredError: '利用規約およびプライバシーポリシーに同意してください。',
  },
  'zh-Hans': {
    navLogin: '登录',
    close: '关闭',
    tabLogin: '登录',
    tabRegister: '注册',
    titleLogin: '登录 RenNode 账号',
    titleRegister: '注册账号',
    titleFindId: '找回账号',
    titleResetPw: '重置密码',
    titleAccount: '我的账号与许可证',
    labelIdentifier: '账号或邮箱',
    labelUsername: '账号（小写字母、数字、_、-，4~24位）',
    labelNickname: '昵称（可选，最多 20 字，不可重复）',
    labelSignupNickname: '昵称（最多 20 字，不可重复）',
    btnCheckNickname: '检查重复',
    nicknameRequired: '请输入昵称。',
    nicknameCheckRequired: '请先检查昵称是否重复。',
    nicknameAvailable: '该昵称可以使用。',
    nicknameTaken: '该昵称已被使用。',
    btnSaveNickname: '保存昵称',
    rowNickname: '昵称',
    rowUsername: '账号 ID',
    rowEmail: '邮箱',
    licenseHeading: '编辑器授权',
    rowEdition: '版本',
    rowStatus: '状态',
    rowIssued: '签发日期',
    licenseActive: '有效 · 导出游戏无水印',
    licenseFree: 'Free 方案 · 导出游戏含标题水印',
    cloudHeading: '云端订阅服务',
    rowCloudPlan: '方案',
    rowAllowance: '额度',
    rowUsage: '用量',
    cloudNone: '未订阅',
    cloudAdmin: 'Cloud Team（管理员权限）',
    cloudAllowance: '存储空间 {storage} · 最多 {members} 人',
    cloudUsage: '已用 {used} / {max} · 房主项目 {owned} 个 · 参与 {joined} 个',
    cloudLoading: '正在加载用量...',
    cloudLoadFailed: '无法加载用量。',
    cloudNoneNote: 'Pro 及以上版本可按月加购。受邀成员无需方案即可参与。',
    labelEmail: '电子邮箱',
    labelCode: '邮箱验证码（6位）',
    labelPassword: '密码（至少8位）',
    labelPasswordConfirm: '确认密码',
    labelCurrentPassword: '当前密码',
    labelNewPassword: '新密码（至少8位）',
    btnSendCode: '发送验证码',
    btnLogin: '登录',
    btnRegister: '完成注册',
    btnFindId: '发送账号至邮箱',
    btnResetPw: '发送临时密码',
    btnChangePw: '修改密码',
    btnLogout: '退出登录',
    btnCopyKey: '复制',
    btnCopied: '已复制',
    btnBackToLogin: '返回登录',
    linkFindId: '找回账号',
    linkResetPw: '忘记密码',
    planFree: 'Free（非商用）',
    planPro: 'Pro（永久许可）',
    planCreator: 'Creator Edition（永久许可）',
    licenseLabel: '专属许可证密钥',
    noLicense: '尚未分配付费许可证（当前为 Free 方案）。',
    mustChangeNotice: '您正在使用临时密码登录，请在下方修改为新密码。',
    pwMismatch: '两次输入的密码不一致。',
    ownedPlanBadge: '当前已拥有方案',
    adminHeading: '管理员：授予测试方案与许可证',
    adminTargetUser: '目标账号',
    adminGrantBtn: '授予方案',
    refreshBtn: '刷新',
    termsAgreeLabel: '注册前我已阅读并同意以下必要条款：',
    termsServiceLink: '服务条款',
    termsPrivacyLink: '隐私政策',
    termsRequiredError: '请勾选同意服务条款与隐私政策。',
  },
  'zh-Hant': {
    navLogin: '登入',
    close: '關閉',
    tabLogin: '登入',
    tabRegister: '註冊',
    titleLogin: '登入 RenNode 帳號',
    titleRegister: '註冊帳號',
    titleFindId: '找回帳號',
    titleResetPw: '重設密碼',
    titleAccount: '我的帳號與授權',
    labelIdentifier: '帳號或電子郵件',
    labelUsername: '帳號（小寫英文、數字、_、-，4~24字）',
    labelNickname: '暱稱（選填，最多 20 字，不可重複）',
    labelSignupNickname: '暱稱（最多 20 字，不可重複）',
    btnCheckNickname: '檢查重複',
    nicknameRequired: '請輸入暱稱。',
    nicknameCheckRequired: '請先檢查暱稱是否重複。',
    nicknameAvailable: '此暱稱可以使用。',
    nicknameTaken: '此暱稱已被使用。',
    btnSaveNickname: '儲存暱稱',
    rowNickname: '暱稱',
    rowUsername: '帳號 ID',
    rowEmail: '電子郵件',
    licenseHeading: '編輯器授權',
    rowEdition: '版本',
    rowStatus: '狀態',
    rowIssued: '核發日期',
    licenseActive: '有效 · 匯出遊戲無浮水印',
    licenseFree: 'Free 方案 · 匯出遊戲含標題浮水印',
    cloudHeading: '雲端訂閱服務',
    rowCloudPlan: '方案',
    rowAllowance: '額度',
    rowUsage: '用量',
    cloudNone: '未訂閱',
    cloudAdmin: 'Cloud Team（管理員權限）',
    cloudAllowance: '儲存空間 {storage} · 最多 {members} 人',
    cloudUsage: '已用 {used} / {max} · 房主專案 {owned} 個 · 參與 {joined} 個',
    cloudLoading: '正在載入用量...',
    cloudLoadFailed: '無法載入用量。',
    cloudNoneNote: 'Pro 以上版本可按月加購。受邀成員無需方案即可參與。',
    labelEmail: '電子郵件',
    labelCode: '電子郵件驗證碼（6位）',
    labelPassword: '密碼（至少8字）',
    labelPasswordConfirm: '確認密碼',
    labelCurrentPassword: '目前密碼',
    labelNewPassword: '新密碼（至少8字）',
    btnSendCode: '發送驗證碼',
    btnLogin: '登入',
    btnRegister: '完成註冊',
    btnFindId: '寄送帳號至信箱',
    btnResetPw: '寄送臨時密碼',
    btnChangePw: '變更密碼',
    btnLogout: '登出',
    btnCopyKey: '複製',
    btnCopied: '已複製',
    btnBackToLogin: '返回登入',
    linkFindId: '找回帳號',
    linkResetPw: '忘記密碼',
    planFree: 'Free（非商用）',
    planPro: 'Pro（永久授權）',
    planCreator: 'Creator Edition（永久授權）',
    licenseLabel: '專屬授權金鑰',
    noLicense: '尚未分配付費授權（目前為 Free 方案）。',
    mustChangeNotice: '您正使用臨時密碼登入，請於下方變更為新密碼。',
    pwMismatch: '兩次輸入的密碼不一致。',
    ownedPlanBadge: '目前擁有的方案',
    adminHeading: '管理員：授予測試方案與授權',
    adminTargetUser: '目標帳號',
    adminGrantBtn: '授予方案',
    refreshBtn: '重新整理',
    termsAgreeLabel: '註冊前我已閱讀並同意以下必要條款：',
    termsServiceLink: '服務條款',
    termsPrivacyLink: '隱私權政策',
    termsRequiredError: '請勾選同意服務條款與隱私權政策。',
  },
};

function el<K extends keyof HTMLElementTagNameMap>(
  tag: K,
  className?: string,
  text?: string,
): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

async function apiJson<T>(url: string, opts: { method?: string; body?: unknown } = {}): Promise<T> {
  const headers: Record<string, string> = { Accept: 'application/json' };
  const init: RequestInit = {
    method: opts.method || 'GET',
    credentials: 'same-origin',
    headers,
  };
  if (opts.body !== undefined) {
    headers['Content-Type'] = 'application/json';
    init.body = JSON.stringify(opts.body);
  }
  const res = await fetch(url, init);
  const data = (await res.json().catch(() => ({}))) as { error?: string };
  if (!res.ok) {
    throw new Error(data.error || `요청이 실패했습니다 (${res.status})`);
  }
  return data as T;
}

export function initAuthUi(initialLang: AppLang): { setLang: (lang: AppLang) => void } {
  let lang: AppLang = initialLang;
  let currentUser: AuthUser | null = null;
  let view: ModalView = 'login';
  let statusMessage = '';
  let statusTone: 'info' | 'error' | 'success' = 'info';
  type CloudSummary = {
    state: 'idle' | 'loading' | 'ready' | 'error';
    usedStorageBytes: number;
    maxStorageBytes: number;
    maxMembers: number;
    owned: number;
    joined: number;
  };
  let cloud: CloudSummary = { state: 'idle', usedStorageBytes: 0, maxStorageBytes: 0, maxMembers: 0, owned: 0, joined: 0 };

  const navBtn = document.getElementById('auth-nav-btn') as HTMLButtonElement | null;
  if (!navBtn) return { setLang: () => {} };

  const dialog = el('dialog', 'auth-dialog');
  dialog.setAttribute('aria-modal', 'true');
  document.body.appendChild(dialog);

  const c = () => COPY[lang] || COPY.ko;

  function planDisplayName(planCode: AuthUser['planCode']): string {
    if (planCode === 'creator') return c().planCreator;
    if (planCode === 'pro') return c().planPro;
    return c().planFree;
  }

  function planShortBadge(planCode: AuthUser['planCode']): string {
    if (planCode === 'creator') return 'Creator';
    if (planCode === 'pro') return 'Pro';
    return 'Free';
  }

  function formatBytes(bytes: number): string {
    const gb = 1024 ** 3;
    if (bytes >= gb) return `${Number.isInteger(bytes / gb) ? bytes / gb : (bytes / gb).toFixed(1)} GB`;
    return `${(bytes / 1024 ** 2).toFixed(1)} MB`;
  }

  async function loadCloudSummary(): Promise<void> {
    cloud = { ...cloud, state: 'loading' };
    try {
      const r = await apiJson<{
        entitlement: { maxMembers: number; maxStorageBytes: number; usedStorageBytes: number };
        projects: { role: string }[];
      }>('/api/collab/status');
      const owned = r.projects.filter((p) => p.role === 'owner').length;
      cloud = {
        state: 'ready',
        usedStorageBytes: Number(r.entitlement.usedStorageBytes || 0),
        maxStorageBytes: Number(r.entitlement.maxStorageBytes || 0),
        maxMembers: Number(r.entitlement.maxMembers || 0),
        owned,
        joined: r.projects.length - owned,
      };
    } catch {
      cloud = { ...cloud, state: 'error' };
    }
    if (view === 'account' && dialog.open) renderDialog();
  }

  function updateNavAndPricing(): void {
    navBtn!.textContent = currentUser
      ? `${currentUser.nickname || currentUser.username} · ${planShortBadge(currentUser.planCode)}`
      : c().navLogin;

    // Reflect active paid plan on pricing cards without enabling disabled checkout buttons
    const proBtn = document.querySelector<HTMLButtonElement>('[data-i18n="tierProCta"]');
    const creatorBtn = document.querySelector<HTMLButtonElement>('[data-i18n="tierCreatorCta"]');
    if (proBtn) {
      if (currentUser?.planCode === 'pro') {
        proBtn.textContent = c().ownedPlanBadge;
        proBtn.dataset.owned = 'true';
      } else {
        delete proBtn.dataset.owned;
      }
    }
    if (creatorBtn) {
      if (currentUser?.planCode === 'creator') {
        creatorBtn.textContent = c().ownedPlanBadge;
        creatorBtn.dataset.owned = 'true';
      } else {
        delete creatorBtn.dataset.owned;
      }
    }
  }

  function setStatus(msg: string, tone: 'info' | 'error' | 'success' = 'info'): void {
    statusMessage = msg;
    statusTone = tone;
  }

  function makeField(
    id: string,
    labelText: string,
    type: string,
    attrs: Record<string, string> = {},
  ): { wrap: HTMLDivElement; input: HTMLInputElement } {
    const wrap = el('div', 'auth-field');
    const label = el('label', 'auth-label', labelText);
    label.htmlFor = id;
    const input = el('input', 'auth-input');
    input.id = id;
    input.type = type;
    for (const [k, v] of Object.entries(attrs)) {
      input.setAttribute(k, v);
    }
    wrap.append(label, input);
    return { wrap, input };
  }

  function renderDialog(): void {
    dialog.replaceChildren();
    const copy = c();

    const frame = el('div', 'auth-dialog__frame');
    const head = el('div', 'auth-dialog__head');
    const titleText =
      view === 'register'
        ? copy.titleRegister
        : view === 'find-id'
          ? copy.titleFindId
          : view === 'reset-pw'
            ? copy.titleResetPw
            : view === 'account'
              ? copy.titleAccount
              : copy.titleLogin;
    const heading = el('h2', 'auth-dialog__title', titleText);
    const closeBtn = el('button', 'auth-close', copy.close);
    closeBtn.type = 'button';
    closeBtn.addEventListener('click', () => dialog.close());
    head.append(heading, closeBtn);
    frame.appendChild(head);

    if (!currentUser && (view === 'login' || view === 'register')) {
      const tabs = el('div', 'auth-tabs');
      const tLogin = el('button', 'auth-tab', copy.tabLogin);
      tLogin.type = 'button';
      tLogin.setAttribute('aria-pressed', view === 'login' ? 'true' : 'false');
      tLogin.addEventListener('click', () => {
        view = 'login';
        setStatus('');
        renderDialog();
      });

      const tReg = el('button', 'auth-tab', copy.tabRegister);
      tReg.type = 'button';
      tReg.setAttribute('aria-pressed', view === 'register' ? 'true' : 'false');
      tReg.addEventListener('click', () => {
        view = 'register';
        setStatus('');
        renderDialog();
      });
      tabs.append(tLogin, tReg);
      frame.appendChild(tabs);
    }

    const body = el('div', 'auth-dialog__body');
    const noticeBox = el('p', 'auth-notice');
    noticeBox.setAttribute('role', 'status');
    const refreshNotice = () => {
      noticeBox.textContent = statusMessage;
      noticeBox.dataset.tone = statusTone;
      noticeBox.hidden = !statusMessage;
    };
    refreshNotice();
    body.appendChild(noticeBox);

    if (view === 'login') {
      const form = el('form', 'auth-form');
      const idF = makeField('auth-login-id', copy.labelIdentifier, 'text', { autocomplete: 'username', required: 'true' });
      const pwF = makeField('auth-login-pw', copy.labelPassword, 'password', { autocomplete: 'current-password', required: 'true' });
      const submitBtn = el('button', 'btn btn--ink auth-submit', copy.btnLogin);
      submitBtn.type = 'submit';

      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        submitBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ user: AuthUser }>('/api/auth/login', {
            method: 'POST',
            body: { identifier: idF.input.value.trim(), password: pwF.input.value, clientType: 'web' },
          });
          currentUser = r.user;
          view = 'account';
          setStatus('');
          updateNavAndPricing();
          renderDialog();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '로그인에 실패했습니다.', 'error');
          refreshNotice();
          submitBtn.disabled = false;
        }
      });

      const links = el('div', 'auth-links');
      const findLink = el('button', 'auth-link-btn', copy.linkFindId);
      findLink.type = 'button';
      findLink.addEventListener('click', () => {
        view = 'find-id';
        setStatus('');
        renderDialog();
      });
      const resetLink = el('button', 'auth-link-btn', copy.linkResetPw);
      resetLink.type = 'button';
      resetLink.addEventListener('click', () => {
        view = 'reset-pw';
        setStatus('');
        renderDialog();
      });
      links.append(findLink, resetLink);

      form.append(idF.wrap, pwF.wrap, submitBtn, links);
      body.appendChild(form);
    } else if (view === 'register') {
      const form = el('form', 'auth-form');
      const userF = makeField('auth-reg-user', copy.labelUsername, 'text', { autocomplete: 'username', required: 'true', maxlength: '24' });
      // Nickname: must pass the duplicate check, and editing it afterwards asks for a new check.
      const nickRow = el('div', 'auth-inline-row');
      const nickF = makeField('auth-reg-nick', copy.labelSignupNickname, 'text', { autocomplete: 'nickname', required: 'true', maxlength: '20' });
      const nickCheckBtn = el('button', 'btn btn--quiet auth-inline-btn', copy.btnCheckNickname);
      nickCheckBtn.type = 'button';
      const normalizeNick = (v: string) => v.trim().replace(/\s+/g, ' ');
      let checkedNickname: string | null = null;
      nickF.input.addEventListener('input', () => {
        checkedNickname = null;
      });
      nickCheckBtn.addEventListener('click', async () => {
        const nickname = normalizeNick(nickF.input.value);
        if (!nickname) {
          setStatus(copy.nicknameRequired, 'error');
          refreshNotice();
          return;
        }
        nickCheckBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ nickname: string; available: boolean }>('/api/auth/nickname/check', {
            method: 'POST',
            body: { nickname },
          });
          checkedNickname = r.available ? r.nickname : null;
          setStatus(r.available ? copy.nicknameAvailable : copy.nicknameTaken, r.available ? 'success' : 'error');
          refreshNotice();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : copy.nicknameTaken, 'error');
          refreshNotice();
        } finally {
          nickCheckBtn.disabled = false;
        }
      });
      nickRow.append(nickF.wrap, nickCheckBtn);
      const emailRow = el('div', 'auth-inline-row');
      const emailF = makeField('auth-reg-email', copy.labelEmail, 'email', { autocomplete: 'email', required: 'true' });
      const sendCodeBtn = el('button', 'btn btn--quiet auth-inline-btn', copy.btnSendCode);
      sendCodeBtn.type = 'button';
      sendCodeBtn.addEventListener('click', async () => {
        const email = emailF.input.value.trim();
        if (!email) {
          setStatus('이메일 주소를 먼저 입력해 주세요.', 'error');
          refreshNotice();
          return;
        }
        sendCodeBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ message: string }>('/api/auth/send-code', {
            method: 'POST',
            body: { email, purpose: 'signup' },
          });
          setStatus(r.message, 'success');
          refreshNotice();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '인증번호 발송에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          sendCodeBtn.disabled = false;
        }
      });
      emailRow.append(emailF.wrap, sendCodeBtn);

      const codeF = makeField('auth-reg-code', copy.labelCode, 'text', { inputmode: 'numeric', maxlength: '6', required: 'true' });
      const pwF = makeField('auth-reg-pw', copy.labelPassword, 'password', { autocomplete: 'new-password', required: 'true' });
      const pw2F = makeField('auth-reg-pw2', copy.labelPasswordConfirm, 'password', { autocomplete: 'new-password', required: 'true' });

      const consentWrap = el('div', 'auth-consent');
      const consentRow = el('label', 'auth-consent__row');
      consentRow.htmlFor = 'auth-reg-terms';
      const consentCheck = el('input', 'auth-consent__check');
      consentCheck.type = 'checkbox';
      consentCheck.id = 'auth-reg-terms';
      consentCheck.required = true;
      const consentText = el('span', 'auth-consent__text', copy.termsAgreeLabel);
      consentRow.append(consentCheck, consentText);

      const consentLinks = el('div', 'auth-consent__links');
      const svcLink = el('a', 'auth-consent__link', copy.termsServiceLink);
      svcLink.href = `./terms.html?lang=${encodeURIComponent(lang)}#service-terms`;
      svcLink.target = '_blank';
      svcLink.rel = 'noopener noreferrer';
      const prvLink = el('a', 'auth-consent__link', copy.termsPrivacyLink);
      prvLink.href = `./terms.html?lang=${encodeURIComponent(lang)}#privacy-policy`;
      prvLink.target = '_blank';
      prvLink.rel = 'noopener noreferrer';
      consentLinks.append(svcLink, prvLink);
      consentWrap.append(consentRow, consentLinks);

      const submitBtn = el('button', 'btn btn--ink auth-submit', copy.btnRegister);
      submitBtn.type = 'submit';

      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        if (pwF.input.value !== pw2F.input.value) {
          setStatus(copy.pwMismatch, 'error');
          refreshNotice();
          return;
        }
        if (!consentCheck.checked) {
          setStatus(copy.termsRequiredError, 'error');
          refreshNotice();
          return;
        }
        if (!checkedNickname || checkedNickname !== normalizeNick(nickF.input.value)) {
          setStatus(copy.nicknameCheckRequired, 'error');
          refreshNotice();
          nickF.input.focus();
          return;
        }
        submitBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ user: AuthUser }>('/api/auth/register', {
            method: 'POST',
            body: {
              username: userF.input.value.trim().toLowerCase(),
              email: emailF.input.value.trim(),
              code: codeF.input.value.trim(),
              password: pwF.input.value,
              clientType: 'web',
              nickname: checkedNickname,
            },
          });
          currentUser = r.user;
          view = 'account';
          setStatus('회원가입이 완료되었습니다.', 'success');
          updateNavAndPricing();
          renderDialog();
        } catch (err) {
          // Someone took the nickname after the check: ask for a new one.
          if (err instanceof Error && err.message === '이미 사용 중인 닉네임입니다.') checkedNickname = null;
          setStatus(err instanceof Error ? err.message : '회원가입에 실패했습니다.', 'error');
          refreshNotice();
          submitBtn.disabled = false;
        }
      });

      form.append(userF.wrap, nickRow, emailRow, codeF.wrap, pwF.wrap, pw2F.wrap, consentWrap, submitBtn);
      body.appendChild(form);
    } else if (view === 'find-id') {
      const form = el('form', 'auth-form');
      const emailF = makeField('auth-find-email', copy.labelEmail, 'email', { autocomplete: 'email', required: 'true' });
      const submitBtn = el('button', 'btn btn--ink auth-submit', copy.btnFindId);
      submitBtn.type = 'submit';

      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        submitBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ message: string }>('/api/auth/find-id', {
            method: 'POST',
            body: { email: emailF.input.value.trim() },
          });
          setStatus(r.message, 'success');
          refreshNotice();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '요청 처리에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          submitBtn.disabled = false;
        }
      });

      const backBtn = el('button', 'auth-link-btn', copy.btnBackToLogin);
      backBtn.type = 'button';
      backBtn.addEventListener('click', () => {
        view = 'login';
        setStatus('');
        renderDialog();
      });

      form.append(emailF.wrap, submitBtn, backBtn);
      body.appendChild(form);
    } else if (view === 'reset-pw') {
      const form = el('form', 'auth-form');
      const userF = makeField('auth-reset-user', copy.labelUsername, 'text', { autocomplete: 'username', required: 'true' });
      const emailRow = el('div', 'auth-inline-row');
      const emailF = makeField('auth-reset-email', copy.labelEmail, 'email', { autocomplete: 'email', required: 'true' });
      const sendCodeBtn = el('button', 'btn btn--quiet auth-inline-btn', copy.btnSendCode);
      sendCodeBtn.type = 'button';
      sendCodeBtn.addEventListener('click', async () => {
        const username = userF.input.value.trim().toLowerCase();
        const email = emailF.input.value.trim();
        if (!username || !email) {
          setStatus('아이디와 이메일을 모두 입력해 주세요.', 'error');
          refreshNotice();
          return;
        }
        sendCodeBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ message: string }>('/api/auth/send-code', {
            method: 'POST',
            body: { username, email, purpose: 'reset_password' },
          });
          setStatus(r.message, 'success');
          refreshNotice();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '인증번호 발송에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          sendCodeBtn.disabled = false;
        }
      });
      emailRow.append(emailF.wrap, sendCodeBtn);

      const codeF = makeField('auth-reset-code', copy.labelCode, 'text', { inputmode: 'numeric', maxlength: '6', required: 'true' });
      const submitBtn = el('button', 'btn btn--ink auth-submit', copy.btnResetPw);
      submitBtn.type = 'submit';

      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        submitBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ message: string }>('/api/auth/reset-password', {
            method: 'POST',
            body: {
              username: userF.input.value.trim().toLowerCase(),
              email: emailF.input.value.trim(),
              code: codeF.input.value.trim(),
            },
          });
          setStatus(r.message, 'success');
          refreshNotice();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '임시 비밀번호 발급에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          submitBtn.disabled = false;
        }
      });

      const backBtn = el('button', 'auth-link-btn', copy.btnBackToLogin);
      backBtn.type = 'button';
      backBtn.addEventListener('click', () => {
        view = 'login';
        setStatus('');
        renderDialog();
      });

      form.append(userF.wrap, emailRow, codeF.wrap, submitBtn, backBtn);
      body.appendChild(form);
    } else if (view === 'account' && currentUser) {
      if (currentUser.mustChangePassword) {
        const warn = el('p', 'auth-notice', copy.mustChangeNotice);
        warn.dataset.tone = 'error';
        body.appendChild(warn);
      }

      const makeDl = () => {
        const dl = el('dl', 'auth-dl');
        const add = (dtText: string, ddText: string, mono = false, tone?: 'accent' | 'muted') => {
          const row = el('div', 'auth-dl__row');
          const dd = el('dd', mono ? 'mono' : '', ddText);
          if (tone) dd.dataset.tone = tone;
          row.append(el('dt', '', dtText), dd);
          dl.appendChild(row);
        };
        return { dl, add };
      };

      const profile = makeDl();
      profile.add(copy.rowUsername, currentUser.username, true);
      profile.add(copy.rowNickname, currentUser.nickname || '-');
      profile.add(copy.rowEmail, currentUser.maskedEmail, true);
      body.appendChild(profile.dl);

      // Editor license (one-time purchase, perpetual)
      const licBox = el('section', 'auth-license-box');
      licBox.appendChild(el('h3', 'auth-box-heading', copy.licenseHeading));
      const paid = currentUser.planCode !== 'free' && Boolean(currentUser.license?.licenseKey);
      const lic = makeDl();
      lic.add(copy.rowEdition, planDisplayName(currentUser.planCode), false, paid ? 'accent' : undefined);
      lic.add(copy.rowStatus, paid ? copy.licenseActive : copy.licenseFree, false, paid ? undefined : 'muted');
      const issued = currentUser.license?.issuedAt || currentUser.planPurchasedAt;
      if (paid && issued) lic.add(copy.rowIssued, String(issued).slice(0, 10), true);
      licBox.appendChild(lic.dl);
      if (paid && currentUser.license) {
        licBox.appendChild(el('div', 'auth-label', copy.licenseLabel));
        const keyRow = el('div', 'auth-license-row');
        const codeEl = el('code', 'mono auth-license-key', currentUser.license.licenseKey);
        const copyBtn = el('button', 'btn-inline', copy.btnCopyKey);
        copyBtn.type = 'button';
        copyBtn.addEventListener('click', async () => {
          try {
            await navigator.clipboard.writeText(currentUser!.license!.licenseKey);
            copyBtn.textContent = copy.btnCopied;
            window.setTimeout(() => {
              copyBtn.textContent = copy.btnCopyKey;
            }, 1500);
          } catch {
            // ignore clipboard failure
          }
        });
        keyRow.append(codeEl, copyBtn);
        licBox.appendChild(keyRow);
      } else {
        licBox.appendChild(el('p', 'auth-muted', copy.noLicense));
      }
      body.appendChild(licBox);

      // Cloud subscription (monthly add-on, only the project host needs one)
      const cloudBox = el('section', 'auth-license-box');
      cloudBox.appendChild(el('h3', 'auth-box-heading', copy.cloudHeading));
      const addon = currentUser.cloudAddon;
      const hosting = addon === 'cloud_basic' || addon === 'cloud_team' || currentUser.role === 'admin';
      const planName =
        addon === 'cloud_team' ? 'Cloud Team' : addon === 'cloud_basic' ? 'Cloud Basic' : currentUser.role === 'admin' ? copy.cloudAdmin : copy.cloudNone;
      const cl = makeDl();
      cl.add(copy.rowCloudPlan, planName, false, hosting ? 'accent' : undefined);
      if (hosting) {
        const members = cloud.state === 'ready' ? cloud.maxMembers : addon === 'cloud_basic' ? 2 : 5;
        const maxBytes = cloud.state === 'ready' ? cloud.maxStorageBytes : (addon === 'cloud_basic' ? 20 : 60) * 1024 ** 3;
        cl.add(copy.rowAllowance, copy.cloudAllowance.replace('{storage}', formatBytes(maxBytes)).replace('{members}', String(members)));
        const usageText =
          cloud.state === 'ready'
            ? copy.cloudUsage
                .replace('{used}', formatBytes(cloud.usedStorageBytes))
                .replace('{max}', formatBytes(maxBytes))
                .replace('{owned}', String(cloud.owned))
                .replace('{joined}', String(cloud.joined))
            : cloud.state === 'error'
              ? copy.cloudLoadFailed
              : copy.cloudLoading;
        cl.add(copy.rowUsage, usageText, false, cloud.state === 'ready' ? undefined : 'muted');
        cloudBox.appendChild(cl.dl);
        if (cloud.state === 'ready' && maxBytes > 0) {
          const meter = el('div', 'auth-meter');
          const fill = el('div', 'auth-meter__fill');
          const frac = Math.min(1, Math.max(0, cloud.usedStorageBytes / maxBytes));
          fill.style.width = `${(frac * 100).toFixed(1)}%`;
          if (frac > 0.9) fill.dataset.tone = 'warn';
          meter.setAttribute('role', 'meter');
          meter.setAttribute('aria-valuemin', '0');
          meter.setAttribute('aria-valuemax', String(maxBytes));
          meter.setAttribute('aria-valuenow', String(cloud.usedStorageBytes));
          meter.setAttribute('aria-label', copy.rowUsage);
          meter.appendChild(fill);
          cloudBox.appendChild(meter);
        }
        if (cloud.state === 'idle') void loadCloudSummary();
      } else {
        cloudBox.appendChild(cl.dl);
        cloudBox.appendChild(el('p', 'auth-muted', copy.cloudNoneNote));
      }
      body.appendChild(cloudBox);

      // Nickname section (unique, up to 20 characters; empty clears it)
      const nickForm = el('form', 'auth-form auth-section');
      const nickF = makeField('auth-nickname', copy.labelNickname, 'text', { autocomplete: 'nickname', maxlength: '20' });
      nickF.input.value = currentUser.nickname || '';
      const nickBtn = el('button', 'btn btn--quiet auth-submit', copy.btnSaveNickname);
      nickBtn.type = 'submit';
      nickForm.addEventListener('submit', async (e) => {
        e.preventDefault();
        nickBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ user: AuthUser; message: string }>('/api/auth/nickname', {
            method: 'POST',
            body: { nickname: nickF.input.value },
          });
          currentUser = r.user;
          updateNavAndPricing();
          setStatus(r.message, 'success');
          renderDialog();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '닉네임 변경에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          nickBtn.disabled = false;
        }
      });
      nickForm.append(nickF.wrap, nickBtn);
      body.appendChild(nickForm);

      // Password change section
      const pwForm = el('form', 'auth-form auth-section');
      const curPwF = makeField('auth-cur-pw', copy.labelCurrentPassword, 'password', { autocomplete: 'current-password', required: 'true' });
      const newPwF = makeField('auth-new-pw', copy.labelNewPassword, 'password', { autocomplete: 'new-password', required: 'true' });
      const chgBtn = el('button', 'btn btn--quiet auth-submit', copy.btnChangePw);
      chgBtn.type = 'submit';
      pwForm.addEventListener('submit', async (e) => {
        e.preventDefault();
        chgBtn.disabled = true;
        setStatus('');
        refreshNotice();
        try {
          const r = await apiJson<{ message: string }>('/api/auth/change-password', {
            method: 'POST',
            body: { currentPassword: curPwF.input.value, newPassword: newPwF.input.value },
          });
          if (currentUser) currentUser.mustChangePassword = false;
          curPwF.input.value = '';
          newPwF.input.value = '';
          setStatus(r.message, 'success');
          renderDialog();
        } catch (err) {
          setStatus(err instanceof Error ? err.message : '비밀번호 변경에 실패했습니다.', 'error');
          refreshNotice();
        } finally {
          chgBtn.disabled = false;
        }
      });
      pwForm.append(curPwF.wrap, newPwF.wrap, chgBtn);
      body.appendChild(pwForm);

      // Admin-only plan grant panel (only visible when authenticated user has role === 'admin')
      if (currentUser.role === 'admin') {
        const adminForm = el('form', 'auth-form auth-section');
        adminForm.appendChild(el('h3', 'auth-subhead', copy.adminHeading));
        const targetF = makeField('auth-admin-target', copy.adminTargetUser, 'text', {
          value: currentUser.username,
          required: 'true',
        });
        targetF.input.value = currentUser.username;

        const planWrap = el('div', 'auth-field');
        const planLabel = el('label', 'auth-label', '플랜 선택');
        planLabel.htmlFor = 'auth-admin-plan';
        const planSelect = el('select', 'auth-input') as HTMLSelectElement;
        planSelect.id = 'auth-admin-plan';
        for (const [val, txt] of [
          ['pro', 'Pro (고유 라이선스 발급)'],
          ['creator', 'Creator Edition (고유 라이선스 발급)'],
          ['free', 'Free (유료 라이선스 회수)'],
        ]) {
          const opt = el('option', '', txt);
          opt.value = val;
          planSelect.appendChild(opt);
        }
        planWrap.append(planLabel, planSelect);

        const grantBtn = el('button', 'btn btn--ink auth-submit', copy.adminGrantBtn);
        grantBtn.type = 'submit';
        adminForm.addEventListener('submit', async (e) => {
          e.preventDefault();
          grantBtn.disabled = true;
          setStatus('');
          refreshNotice();
          try {
            const r = await apiJson<{ user: AuthUser }>('/api/admin/licenses/grant', {
              method: 'POST',
              body: {
                username: targetF.input.value.trim().toLowerCase(),
                planCode: planSelect.value,
                source: 'admin',
                note: '웹 관리자 테스트 부여',
              },
            });
            if (currentUser && r.user.username === currentUser.username) {
              currentUser = r.user;
              updateNavAndPricing();
            }
            const keyInfo = r.user.license?.licenseKey ? ` (${r.user.license.licenseKey})` : '';
            setStatus(`${r.user.username} 계정에 ${r.user.planCode.toUpperCase()} 플랜이 적용되었습니다.${keyInfo}`, 'success');
            renderDialog();
          } catch (err) {
            setStatus(err instanceof Error ? err.message : '플랜 부여에 실패했습니다.', 'error');
            refreshNotice();
          } finally {
            grantBtn.disabled = false;
          }
        });
        adminForm.append(targetF.wrap, planWrap, grantBtn);
        body.appendChild(adminForm);
      }

      const footActions = el('div', 'auth-links');
      const refreshBtn = el('button', 'auth-link-btn', copy.refreshBtn);
      refreshBtn.type = 'button';
      refreshBtn.addEventListener('click', async () => {
        await syncMe();
        setStatus('계정 및 라이선스 정보를 새로고침했습니다.', 'success');
        renderDialog();
      });
      const logoutBtn = el('button', 'auth-link-btn auth-link-btn--danger', copy.btnLogout);
      logoutBtn.type = 'button';
      logoutBtn.addEventListener('click', async () => {
        await apiJson('/api/auth/logout', { method: 'POST' }).catch(() => {});
        currentUser = null;
        view = 'login';
        setStatus('로그아웃되었습니다.', 'info');
        updateNavAndPricing();
        renderDialog();
      });
      footActions.append(refreshBtn, logoutBtn);
      body.appendChild(footActions);
    }

    frame.appendChild(body);
    dialog.appendChild(frame);
  }

  async function syncMe(): Promise<void> {
    try {
      const r = await apiJson<{ user: AuthUser }>('/api/auth/me');
      currentUser = r.user;
    } catch {
      currentUser = null;
    }
    updateNavAndPricing();
  }

  navBtn.addEventListener('click', () => {
    view = currentUser ? 'account' : 'login';
    setStatus('');
    if (cloud.state !== 'loading') cloud = { ...cloud, state: 'idle' };  // refresh usage on every open
    dialog.showModal();
    renderDialog();
  });

  dialog.addEventListener('click', (e) => {
    if (e.target === dialog) dialog.close();
  });

  updateNavAndPricing();
  void syncMe();

  return {
    setLang(nextLang: AppLang) {
      lang = nextLang;
      updateNavAndPricing();
      if (dialog.open) renderDialog();
    },
  };
}
