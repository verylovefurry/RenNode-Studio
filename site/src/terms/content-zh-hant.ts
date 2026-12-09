import type { TermsLocaleBundle } from './types';

export const TERMS_ZH_HANT: TermsLocaleBundle = {
  ui: {
    htmlLang: 'zh-Hant',
    pageTitle: '服務條款與政策 - RenNode Studio',
    pageDesc:
      '查閱 RenNode Studio 服務條款、軟體授權協議、隱私權政策及目前已上線功能對應之營運規範。',
    skipToContent: '跳至主要內容',
    navAriaLabel: '主選單',
    homeAriaLabel: 'RenNode Studio 首頁',
    langSelectAria: '選擇語言',
    menuToggleAria: '開啟選單',
    navProduct: '產品說明',
    navDownload: '下載',
    navPricing: '方案價格',
    navManual: '使用指南',
    navTerms: '條款與政策',
    tocToggleLabel: '條款目錄',
    tocHeading: '條款文件列表',
    tocDocsLabel: '選擇文件',
    tocArticlesLabel: '條款導覽',
    docCountLabel: '條',
    effectiveLabel: '生效日期',
    printBtn: '列印 / 匯出 PDF',
    governingNotice:
      '本條款以韓文正本為準，面向包含韓國在內的全球使用者統一適用。若各語系譯文有任何歧異，以韓文正本為準。',
    featureScopeNote:
      '目前僅顯示已正式實作並釋出之功能對應條款。付費結帳、雲端自動建置、本機 AI 助手、素材商店等尚未實作功能的條款，將於該功能正式更新時同步顯示。',
    footerLangsAria: '支援語言快速切換',
    footerNote:
      'RenNode Studio 條款說明頁面。頁面僅顯示目前開放功能適用條款，隨版本更新同步修訂。',
    footerContact: '聯絡我們',
    footerSdkNote:
      '軟體本身不含 Ren’Py SDK，將依使用者確認後從 GitHub 官方發布頁面下載設定。',
    backToTop: '返回頂部',
  },
  docs: [
    {
      id: 'service-terms',
      shortTitle: '服務條款',
      title: 'RenNode Studio 服務條款',
      effectiveDate: '2026-12-09',
      summary:
        '規範 RenNode Studio 官方網站、Windows 原生編輯器及線上服務之使用條件與雙方權利義務。',
      articles: [
        {
          id: 'svc-purpose',
          title: '適用範圍',
          paragraphs: [
            {
              text: '本條款規範您使用 RenNode Studio（以下稱「營運方」）向包含韓國在內全球使用者提供之桌面應用程式（以下稱「本軟體」）、官方網站及相關線上服務（統稱「本服務」）之權利與義務。',
            },
            {
              text: '本服務不包含自營遊戲發行商店或遊戲啟動器，僅適用於創作工具與相關生態系功能。',
            },
          ],
        },
        {
          id: 'svc-definitions',
          title: '名詞定義',
          paragraphs: [{ text: '本條款使用之主要名詞定義如下：' }],
          bullets: [
            {
              text: '「本軟體」指以 C++20/Win32/Direct2D 開發之 RenNode Studio 原生編輯器與隨附工具（例如 RenNodeInspector）。',
            },
            {
              text: '「專案」指使用者透過本軟體建立、編輯、匯入或匯出之 Ren’Py（.rpy）腳本、設定檔與資源檔案。',
            },
            {
              text: '「帳號」指使用者於網站或軟體內透過電子郵件驗證註冊之帳號。',
              requires: 'accounts',
            },
            {
              text: '「付費授權」指透過單次買斷付款或正式授予程序取得永久有效之 Pro 或 Creator Edition 授權。',
              requires: 'paidLicense',
            },
            {
              text: '「雲端協作服務」指透過 Cloud Basic 或 Cloud Team 方案，提供雲端專案儲存、即時多人共同編輯及團隊邀請功能之選購附加服務。',
              requires: 'cloudCollab',
            },
            {
              text: '「素材商店」指創作者上架販售素材、使用者以非專屬授權購買下載之通訊販售仲介數位市場。',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'svc-account',
          title: '帳號註冊與管理',
          requires: 'accounts',
          paragraphs: [
            {
              text: '使用者應以本人可收信之有效電子郵件及 6 位數驗證碼、符合格式之帳號及密碼進行註冊。',
            },
            {
              text: '若冒用他人信箱或提供不實資料，營運方得限制或刪除該帳號。密碼與登入工作階段憑證由使用者自行妥善保管。',
            },
            {
              text: '若使用重設密碼流程核發之臨時密碼登入，使用者應立即於帳戶設定變更為新密碼。',
            },
          ],
        },
        {
          id: 'svc-prohibited',
          title: '禁止事項與安全規範',
          paragraphs: [{ text: '使用本服務與軟體時，不得從事以下行為：' }],
          bullets: [
            {
              text: '規避反編譯保護機制，嘗試匯入已打包之遊戲執行檔（.exe）、封裝檔（.rpa/.rpak/.rpi）、無原始碼 .rpyc 或反編譯產物。',
            },
            {
              text: '擅自移除、竄改免費版作品標題畫面浮水印或鑑識識別中繼資料（隱寫術、PNG 區塊等），或將免費版建置產物用於商業用途。',
            },
            {
              text: '對 API 發起異常高頻請求、偽造認證、劫持工作階段或上傳惡意程式碼等影響服務穩定性之行為。',
              requires: 'accounts',
            },
            {
              text: '嘗試逆向工程、規避或擷取用戶端純記憶體解密、信封加密金鑰核發流程與防禦性保護提示。',
              requires: 'assetStore',
            },
            {
              text: '於素材商店註冊含色情或性元素之素材、侵權內容，或於商品詳情頁面刊登任何外部連結（含導流資訊）。',
              requires: 'assetStore',
            },
            {
              text: '向不願接收的使用者重複寄送協作邀請，或於雲端儲存空間上傳侵害他人權利之資料、惡意檔案或與專案無關之檔案。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-sdk-updates',
          title: '外部 SDK 連線與更新檢查',
          paragraphs: [
            {
              text: '本軟體不內建 Ren’Py SDK，僅於使用者同意後自 GitHub 官方發布頁下載並經 SHA-256 驗證後串接，第三方 SDK 適用其各自授權條款。',
            },
            {
              text: '軟體啟動時得向 GitHub Releases（verylovefurry/RenNode-Studio）確認最新版本，使用者可選擇立即更新、稍後提醒或維持目前版本。',
            },
          ],
        },
        {
          id: 'svc-disclaimer',
          title: '免責聲明與責任限制',
          paragraphs: [
            {
              text: '本服務與軟體依「現狀」提供，不提供任何明示或默示之擔保。使用者應自行透過本機備份或版本控管保存專案。',
            },
            {
              text: '除法律強制規定或營運方故意及重大過失外，免費軟體使用所生之間接損害或資料遺失，營運方不負賠償責任。',
            },
            {
              text: '素材商店採通訊販售仲介架構，個別素材品質、著作權適法性及買賣雙方爭議之第一責任由上架賣家負擔。',
              requires: 'assetStore',
            },
            {
              text: '雲端協作服務可能因網路狀況、伺服器維護或故障而暫時延遲或中斷。除營運方有故意或重大過失外，營運方不對同步延遲或同時編輯衝突導致之修改內容遺失負責。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-changes-law',
          title: '條款修訂與準據法',
          paragraphs: [
            {
              text: '當新功能正式推出或相關法規修正時，營運方將於網站公告修訂內容與生效日。',
            },
            {
              text: '本條款適用大韓民國法律，並以韓文版本作為解釋基準。',
            },
          ],
        },
      ],
    },
    {
      id: 'software-license',
      shortTitle: '軟體授權協議',
      title: 'RenNode Studio 軟體授權協議',
      effectiveDate: '2026-12-09',
      summary:
        '規範免費版非商用與浮水印條件、單次買斷永久商業授權、防竄改條款與第三方授權聲明。',
      articles: [
        {
          id: 'lic-free',
          title: '免費版授權與非商用限制',
          paragraphs: [
            {
              text: '營運方授予使用者永久免費使用 RenNode Studio Free 版 V1.0 核心編輯器功能之非專屬、不可轉讓授權。',
            },
            {
              text: '免費版輸出之作品將包含標題畫面浮水印及六重鑑識識別資料，僅限用於非商業用途。嚴禁進行付費販售、付費贊助解鎖、廣告營利等任何商業發行。',
            },
          ],
        },
        {
          id: 'lic-paid',
          title: 'Pro 與 Creator Edition 永久商業授權',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: '單次購買 Pro 或 Creator Edition 並獲發有效授權金鑰後，使用者得永久使用對應功能，並無浮水印製作與發行商業作品。',
            },
            {
              text: '專屬授權金鑰及離線驗證憑證僅限本人帳號使用，不得轉售、出租、轉讓或與他人共用。',
            },
            {
              text: '自訂檔案串流加密打包（On/Off）僅提供予 Pro 以上授權持有者。',
              requires: 'archiveEncryption',
            },
            {
              text: '多語系 .csv/.xlsx 在地化管理、一鍵體驗版/DLC 打包器與 Steam 成就節點僅提供予 Creator Edition 持有者。',
              requires: 'creatorTools',
            },
          ],
        },
        {
          id: 'lic-paid-refund',
          title: '付費授權退費限制',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: '考量數位軟體授權性質，於授權金鑰簽發啟用或曾使用付費專屬功能後，在適用法律許可範圍內不適用單純反悔之退費。',
            },
          ],
        },
        {
          id: 'lic-user-rights',
          title: '使用者創作權利歸屬',
          paragraphs: [
            {
              text: '使用者運用本軟體創作之原創劇本（.rpy）、介面配置及自有素材，其著作權仍歸使用者所有，但須遵守免費版非商用限制及第三方素材原授權條款。',
            },
          ],
        },
        {
          id: 'lic-restrictions',
          title: '禁止逆向工程與竄改',
          paragraphs: [
            {
              text: '為保護創作者著作權，本軟體會阻擋已編譯遊戲包（.exe, .rpa, .rpak, .rpi）、無原始碼 .rpyc 與反編譯產物之匯入，使用者不得規避防護或修改授權驗證邏輯。',
            },
          ],
        },
        {
          id: 'lic-opensource',
          title: '第三方軟體與 SDK 聲明',
          paragraphs: [
            {
              text: '使用者選擇性下載的 Ren’Py SDK 適用其原有開源授權，且並未封裝於 RenNode Studio 安裝檔中。',
            },
            {
              text: '即時協作功能未使用任何外部開源函式庫，由營運方自行實作。日後如導入 Yjs（MIT）等開源模組，將於 THIRD_PARTY_LICENSES 說明中揭示相應授權條款。',
              requires: 'cloudCollab',
            },
          ],
        },
      ],
    },
    {
      id: 'cloud-collab-terms',
      shortTitle: '雲端與協作條款',
      title: '雲端儲存與即時協作服務條款',
      requires: 'cloudCollab',
      effectiveDate: '2026-12-09',
      summary:
        '約定 Cloud Basic / Cloud Team 方案、團隊邀請與成員管理、即時共同編輯、混合儲存及雲端資料處理規則。',
      articles: [
        {
          id: 'cld-plans',
          title: '方案及以房主為準之使用架構',
          paragraphs: [
            {
              text: '雲端及即時協作服務係由已套用 Cloud Basic 或 Cloud Team 方案之帳號建立雲端專案，並以房主（專案擁有者）身分使用之選購附加服務。目前方案係透過營運方之正式授予程序套用；如開始提供付費訂閱，將事先公告價格、計費週期及取消條件並納入本條款。應用程式上方之即時協作按鈕僅對已套用 Pro 以上授權之帳號顯示。',
            },
            {
              text: 'Cloud Basic 提供最多 20GB 儲存空間、含房主在內最多 2 名成員；Cloud Team 提供最多 60GB、最多 5 名成員。儲存用量以房主擁有之全部雲端專案快照與素材檔案合計計算，超過上限之上傳將不予處理。',
            },
            {
              text: '僅房主需要套用方案。接受邀請之成員不論持有何種方案（包括 Free 方案），均無須另行套用雲端方案即可參與該專案。',
            },
          ],
        },
        {
          id: 'cld-invite',
          title: '團隊邀請與成員管理',
          paragraphs: [
            {
              text: '房主可透過應用程式上方之即時協作按鈕選擇專案後，於協作設定畫面輸入受邀使用者之帳號 ID 寄送邀請。邀請將透過對方應用程式內之通知（鈴鐺）圖示送達，對方可選擇接受或拒絕。接受邀請前無法存取專案內容。',
            },
            {
              text: '成員以編輯者權限修改專案內容與素材。房主可撤回待處理之邀請或移除成員，成員可隨時退出專案。僅房主可刪除雲端專案。',
            },
            {
              text: '共同創作成果之著作權歸屬及使用條件依房主與成員間之約定處理，營運方不介入團隊內部之權利爭議，亦不負相關責任。',
            },
          ],
        },
        {
          id: 'cld-sync',
          title: '即時共同編輯與混合儲存',
          paragraphs: [
            {
              text: '雲端專案透過以 WebSocket 為基礎之即時同步與依項目（節點、連線、腳本、專案設定）合併修改之方式減少同時編輯衝突，並於連線至同一專案之成員間共享游標位置、暱稱及編輯者標示（軟鎖定）狀態。',
            },
            {
              text: '專案修改會自動儲存至雲端，使用者可依專案選擇開啟或關閉本機儲存，於電腦上同時保留副本。多名成員同時修改同一項目時，較晚生效之修改可能優先，因此重要專案請開啟本機儲存或另行備份。',
            },
          ],
        },
        {
          id: 'cld-build',
          title: '雲端 SDK 建置與產物保存',
          requires: 'cloudBuild',
          paragraphs: [
            {
              text: '本機電腦建置不限次數；雲端自動建置（Android/macOS/Web）依方案每月配額計算（Basic 20 次/月，Team 60 次/月）。儲存於 Cloudflare R2 之建置產物每專案僅保留最新 3 份或於產生 7 天後自動刪除。',
            },
          ],
        },
        {
          id: 'cld-termination',
          title: '方案終止與雲端資料處理',
          paragraphs: [
            {
              text: '房主之方案終止或降級後，將限制建立新雲端專案及邀請成員，超過變更後方案上限之上傳可能不予處理。已建立之雲端專案於營運方公告之寬限期內仍可檢視並下載至本機，寬限期屆滿後雲端資料可能遭刪除。',
            },
            {
              text: '房主刪除雲端專案後，該專案之雲端快照、素材檔案、成員參與及邀請資訊將一併刪除且無法復原。成員如有需要，應透過本機儲存功能保留副本。',
            },
          ],
        },
      ],
    },
    {
      id: 'local-ai-terms',
      shortTitle: '本機 AI 條款',
      title: '本機 AI 助手與匿名統計條款',
      requires: 'localAi',
      effectiveDate: '2026-12-09',
      summary:
        '訂明 Zero-Text 原文不上傳保證、Opt-in 匿名演出統計參與條件與 AI 建議免責。',
      articles: [
        {
          id: 'ai-zerotext',
          title: 'Zero-Text 隱私原則',
          paragraphs: [
            {
              text: '劇情對白原文、角色設定與圖像檔案絕不傳送至外部伺服器或訓練管線。輕量級本機 AI 助手僅於使用者本機端進行推論。',
            },
          ],
        },
        {
          id: 'ai-optin',
          title: 'Opt-in 去識別化統計與回饋',
          paragraphs: [
            {
              text: '僅於使用者明確開啟同意（Opt-in）時，內建分類器方上傳不含原文之情境標籤與演出頻率統計，並免費提供「劇本情感曲線報告」。使用者可隨時撤回同意。',
            },
          ],
        },
        {
          id: 'ai-disclaimer',
          title: 'AI 建議免責說明',
          paragraphs: [
            {
              text: '錯字 QA 與演出建議僅供輔助參考，最終校對與發行決策仍由使用者自行負責。',
            },
          ],
        },
      ],
    },
    {
      id: 'asset-store-terms',
      shortTitle: '素材商店條款',
      title: 'RenNode 素材商店服務條款（授權·安全·結算）',
      requires: 'assetStore',
      effectiveDate: '2026-12-09',
      summary:
        '規範素材法律定位、標準使用授權、嚴禁色情性元素與外部連結、內建媒體檢視器、信封加密及抽成稅務結構。',
      articles: [
        {
          id: 'ast-scope',
          title: '營運範圍與素材法律定義',
          paragraphs: [
            {
              text: 'RenNode 素材商店不含自營遊戲商店，與 RenNode Studio 創作工具結合並面向韓國及全球使用者統一營運。',
            },
            {
              text: '包含 GUI 預設、BGM/SFX、角色背景立繪與外掛在內的所有素材，在法律上統一界定為「透過通訊販售仲介業提供之數位商品（含非專屬使用授權）」。',
            },
          ],
        },
        {
          id: 'ast-content-ban',
          title: '嚴禁含性元素之素材上架販售',
          paragraphs: [
            {
              text: '素材商店僅允許健全的一般創作素材上架，無論免費或付費，原則上全面禁止註冊與販售含有性要素（性描寫、裸露、R-18 要素及相當內容）之素材。',
            },
            {
              text: '經 AI 初篩、審核或檢舉查證違規或侵權者，將不經預告立即下架停售，累犯者得永久停權帳號。',
            },
          ],
        },
        {
          id: 'ast-license',
          title: '標準授權（允許·禁止·著作權·退費）',
          paragraphs: [{ text: '購買或免費取得素材即獲得下列統一條件之非專屬、永久使用授權：' }],
          bullets: [
            {
              text: '允許：使用於商業與非商業視覺小說專案，並得依專案需求進行尺寸、色調或格式修改加工。',
            },
            {
              text: '禁止：將素材原檔或修改版以獨立檔案／素材包形態複製、分享、散布、轉售或公開再上傳，以及用於生成式 AI 模型訓練或資料集建置。',
            },
            {
              text: '著作權歸屬：著作權仍屬原作者（賣家）所有，購買行為不移轉著作權本身。',
            },
            {
              text: '退費限制：數位商品一經下載檔案或核發解密金鑰後，即不適用單純反悔之退費。',
            },
          ],
        },
        {
          id: 'ast-links-media',
          title: '禁止外部連結、個人主頁 SNS 連結與內建媒體檢視器',
          paragraphs: [
            {
              text: '所有商品詳情頁面均全面禁止標示外部連結（包含網址或引流座標）。',
            },
            {
              text: '賣家得於個人檔案設定 SNS 連結：常見主流 SNS 無須審核即時套用，個人網站或未認證外部連結則須經營運方安全審核後方可顯示。',
            },
            {
              text: '商品預覽須使用平台內建媒體檢視器：賣家上傳預覽樣本或直接裁切商品內特定區間時，系統將自動辨識副檔名並登錄為音訊條、圖片檢視器或影片檢視器。',
            },
          ],
        },
        {
          id: 'ast-security',
          title: '信封加密與用戶端防禦機制',
          paragraphs: [
            {
              text: '大型素材檔案透過 Cloudflare R2 等雲端儲存空間分發，Hostinger KVM 2 伺服器專責使用者認證、購買權限驗證與金鑰核發。',
            },
            {
              text: '採用信封加密（Envelope Encryption）架構：儲存空間僅保存以該素材專屬 Asset Key 加密一次之檔案（不針對個別買家重複加密），後端僅對已通過購買驗證的使用者核發對應 Asset Key。',
            },
            {
              text: '原生用戶端結合原生編譯實作純記憶體解密以降低明文曝險，並分散嵌入經 Base64 編碼之防禦性提示詞注入警告。嚴禁任何繞過、提取或逆向行為。',
            },
          ],
        },
        {
          id: 'ast-fees-tax',
          title: '上架費、平台抽成與稅務結算結構',
          paragraphs: [
            {
              text: '免費與付費素材之上架費及保證金均為 0 元；為防範濫發，採新進賣家同時待審額度限制及 AI 初篩過濾機制。',
            },
            {
              text: '平台手續費以商品原價為基準計算：一般抽成 20%，商店獨家上架優惠為 15%；PG 金流與跨境匯款手續費另行扣除。',
            },
            {
              text: '因採通訊販售仲介業架構，韓國境內賣家結算時不辦理預扣稅款，於扣除平台抽成與金流手續費後撥付；賣家應自行辦理稅務申報，平台則依規定按季向韓國國稅廳申報販售代理資料。',
            },
          ],
        },
      ],
    },
    {
      id: 'privacy-policy',
      shortTitle: '隱私權政策',
      title: 'RenNode Studio 隱私權政策',
      effectiveDate: '2026-12-09',
      summary:
        '說明目前上線功能所蒐集之個人資料範圍、利用目的、保存期間與處理基礎設施。',
      articles: [
        {
          id: 'prv-items',
          title: '蒐集資料項目',
          paragraphs: [
            {
              text: '瀏覽官網、檢視說明書與下載 Windows 安裝檔無須登入；介面語系偏好僅儲存在瀏覽器 localStorage。',
            },
          ],
          bullets: [
            {
              text: '[帳號功能] 帳號 ID、暱稱（選填）、電子郵件地址、電子郵件驗證紀錄、單向雜湊處理之密碼、使用方案與授權狀態、連線 IP 位址、User-Agent、電腦名稱（應用程式登入時）、工作階段權杖雜湊及安全稽核紀錄。',
              requires: 'accounts',
            },
            {
              text: '[網站登入] 於網站登入時，會使用 1 個維持登入狀態所需之必要 Cookie（rennode_sid，HttpOnly），不使用任何廣告或分析用途之 Cookie。',
              requires: 'accounts',
            },
            {
              text: '[付費授權] 訂單編號、方案代碼、授權金鑰及離線簽章憑證紀錄。',
              requires: 'paidLicense',
            },
            {
              text: '[雲端協作] 上傳之專案快照與素材檔案及其雜湊、專案參與、邀請與通知紀錄，以及即時連線狀態（是否在線、目前工作畫面、游標位置、選取項目）。',
              requires: 'cloudCollab',
            },
            {
              text: '[本機 AI 統計] 僅於使用者明確 Opt-in 授權時收集不含劇本原文之情境標籤與演出頻率統計。',
              requires: 'localAi',
            },
            {
              text: '[素材商店] 買家購買與金鑰核發紀錄；賣家結算收款資訊、個人主頁 SNS 連結及按季申報國稅廳銷售代理資料所需法定資訊。',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'prv-purpose',
          title: '資料利用目的',
          paragraphs: [{ text: '所蒐集資料僅限於維持已啟用功能之運作與安全稽核：' }],
          bullets: [
            { text: '提供官方安裝檔與版本驗證資訊。' },
            { text: '識別會員，寄送 6 位數驗證碼、帳號 ID 通知、臨時密碼及方案與授權核發通知郵件，防範異常登入並進行安全稽核。', requires: 'accounts' },
            { text: '核對付費授權狀態與離線驗證憑證。', requires: 'paidLicense' },
            { text: '同步雲端專案、寄送團隊邀請通知，並依方案管理儲存用量與成員人數。', requires: 'cloudCollab' },
            {
              text: '參與雲端專案時，向同一專案之成員顯示您的帳號 ID 與暱稱（如已設定）、連線狀態、游標位置及選取項目。',
              requires: 'cloudCollab',
            },
            { text: '驗證素材授權、核發信封金鑰、執行賣家撥款結算及履行按季稅務申報義務。', requires: 'assetStore' },
          ],
        },
        {
          id: 'prv-retention',
          title: '保存期間與刪除',
          paragraphs: [{ text: '於目的達成後除依法應保存者外均將儘速刪除：' }],
          bullets: [
            { text: '信箱驗證碼於 10 分鐘後到期或經使用後立即失效。', requires: 'accounts' },
            { text: '登入工作階段：網站 14 天、應用程式 90 天後失效；登出時刪除該工作階段，重設密碼時刪除全部工作階段，變更密碼時刪除目前裝置以外之其他工作階段。', requires: 'accounts' },
            { text: 'Cloudflare R2 雲端建置產物每專案僅保留最新 3 份或於產生 7 天後自動刪除。', requires: 'cloudBuild' },
            { text: '交易及販售代理結算紀錄依法最長保存 5 年。', requires: 'assetStore' },
            {
              text: '即時連線狀態（游標位置、選取項目等）：僅於伺服器記憶體中處理，中斷連線後立即銷毀。',
              requires: 'cloudCollab',
            },
            {
              text: '雲端專案資料（快照與素材檔案）：房主刪除專案後立即刪除；方案終止時於寬限期屆滿後刪除。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-infrastructure',
          title: '委託處理與技術架構',
          paragraphs: [{ text: '服務運作可能使用以下技術基礎設施：' }],
          bullets: [
            { text: 'GitHub Releases API（官方安裝檔及 Ren’Py SDK 發布資訊）。' },
            { text: '電子郵件寄送（Brevo）：寄送註冊驗證碼、帳號 ID 通知、臨時密碼及方案與授權核發通知郵件。', requires: 'accounts' },
            { text: 'Hostinger KVM 2 伺服器與 PostgreSQL（帳號、工作階段與授權中繼資料）。', requires: 'accounts' },
            { text: 'Cloudflare R2（加密素材及建置產物分發）。', requires: 'assetStore' },
            {
              text: 'Hostinger KVM 2 伺服器儲存空間：保存雲端專案快照與素材檔案（如移轉至 Cloudflare R2 等其他儲存空間，將事先公告）。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-rights',
          title: '使用者權利與聯絡方式',
          paragraphs: [
            {
              text: '您得隨時查閱、更正個人資料，變更密碼並申請刪除帳號。網站語言設定可於瀏覽器儲存空間清除，登入 Cookie 可透過登出或瀏覽器設定刪除。',
            },
            {
              text: '如有隱私或條款相關洽詢及刪除帳號申請，請寄信至 support@rennode.com。',
            },
          ],
        },
      ],
    },
  ],
};
