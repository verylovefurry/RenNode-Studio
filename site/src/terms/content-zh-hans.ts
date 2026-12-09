import type { TermsLocaleBundle } from './types';

export const TERMS_ZH_HANS: TermsLocaleBundle = {
  ui: {
    htmlLang: 'zh-Hans',
    pageTitle: '服务条款与政策 - RenNode Studio',
    pageDesc:
      '查看 RenNode Studio 服务条款、软件许可协议、隐私政策及当前已上线功能对应的运营规则。',
    skipToContent: '跳至正文',
    navAriaLabel: '主导航',
    homeAriaLabel: 'RenNode Studio 首页',
    langSelectAria: '选择语言',
    menuToggleAria: '打开菜单',
    navProduct: '产品说明',
    navDownload: '下载',
    navPricing: '价格',
    navManual: '使用指南',
    navTerms: '条款与政策',
    tocToggleLabel: '条款目录',
    tocHeading: '条款文档列表',
    tocDocsLabel: '选择文档',
    tocArticlesLabel: '条款导航',
    docCountLabel: '条',
    effectiveLabel: '生效日期',
    printBtn: '打印 / 导出 PDF',
    governingNotice:
      '本条款以韩文版本为准，面向包括韩国在内的全球用户统一适用。若不同语言译文存在歧义，以韩文正本为准。',
    featureScopeNote:
      '当前仅展示已正式上线并实现的功能对应的条款。付费购买、云端自动构建、本地 AI 助手、素材商店等未上线功能的条款将在相关功能同步更新后一并开放显示。',
    footerLangsAria: '支持语言快速切换',
    footerNote:
      'RenNode Studio 条款说明页面。页面仅显示当前已开放功能适用条款，随产品迭代同步更新。',
    footerContact: '联系我们',
    footerSdkNote:
      '软件本身不包含 Ren’Py SDK，需由用户确认后从 GitHub 官方发布源下载配置。',
    backToTop: '返回顶部',
  },
  docs: [
    {
      id: 'service-terms',
      shortTitle: '服务条款',
      title: 'RenNode Studio 服务条款',
      effectiveDate: '2026-12-09',
      summary:
        '约定 RenNode Studio 官方网站、Windows 原生编辑器及相关在线服务的使用规则与双方权利义务。',
      articles: [
        {
          id: 'svc-purpose',
          title: '适用范围',
          paragraphs: [
            {
              text: '本条款规范您对 RenNode Studio（下称“运营方”）面向包括韩国在内的全球用户提供的桌面应用程序（下称“软件”）、官方网站及相关在线服务（统称“服务”）的使用。',
            },
            {
              text: '本服务不包含自营游戏分发商店或游戏启动器，仅适用于创作工具及相关生态功能。',
            },
          ],
        },
        {
          id: 'svc-definitions',
          title: '术语定义',
          paragraphs: [{ text: '本条款中下列术语具有如下含义：' }],
          bullets: [
            {
              text: '“软件”指基于 C++20/Win32/Direct2D 构建的 RenNode Studio 原生编辑器及配套工具（如 RenNodeInspector）。',
            },
            {
              text: '“项目”指用户通过本软件创建、编辑、导入或导出的 Ren’Py（.rpy）脚本、配置及资源。',
            },
            {
              text: '“账号”指用户在网站或应用内通过邮箱验证注册的 RenNode 账号。',
              requires: 'accounts',
            },
            {
              text: '“付费许可”指通过一次性买断或官方授权获得的永久有效的 Pro 或 Creator Edition 授权。',
              requires: 'paidLicense',
            },
            {
              text: '“云端协作服务”指通过 Cloud Basic 或 Cloud Team 方案提供云端项目存储、实时多人协同编辑及团队邀请功能的可选附加服务。',
              requires: 'cloudCollab',
            },
            {
              text: '“素材商店”指创作者发布销售素材、用户以非独占许可购买下载的通信销售中介数字市场。',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'svc-account',
          title: '账号注册与管理',
          requires: 'accounts',
          paragraphs: [
            {
              text: '用户需使用本人可接收邮件的有效邮箱及 6 位验证码、符合规则的用户名和密码完成注册。',
            },
            {
              text: '如冒用他人邮箱或提交虚假信息，账号可能被限制或注销。用户应妥善保管密码及登录凭证。',
            },
            {
              text: '若使用找回密码流程签发的临时密码登录，用户须立即修改为新密码。',
            },
          ],
        },
        {
          id: 'svc-prohibited',
          title: '禁止行为与安全规范',
          paragraphs: [{ text: '用户在使用本服务与软件时不得实施以下行为：' }],
          bullets: [
            {
              text: '绕过防反编译保护机制，强行导入已打包的游戏执行文件（.exe）、资源包（.rpa/.rpak/.rpi）、无源码 .rpyc 或反编译产物。',
            },
            {
              text: '擅自去除、篡改免费版作品标题画面水印或取证标识元数据（隐写、PNG 区块等），或将免费版导出内容用于商业用途。',
            },
            {
              text: '恶意高频请求接口、伪造认证、劫持会话或上传恶意负载等破坏服务稳定性的行为。',
              requires: 'accounts',
            },
            {
              text: '尝试逆向、绕过或提取客户端内存解密流程、信封加密密钥下发机制及分布式防御警告信息。',
              requires: 'assetStore',
            },
            {
              text: '在素材商店上传含色情或性暗示元素的内容、侵权素材，或在商品详情页内发布外部链接（含导流坐标）。',
              requires: 'assetStore',
            },
            {
              text: '向不愿接收的用户反复发送协作邀请，或向云端存储上传侵犯他人权利的资料、恶意文件或与项目无关的文件。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-sdk-updates',
          title: '外部 SDK 联动与版本更新',
          paragraphs: [
            {
              text: '软件不内置 Ren’Py SDK，仅在用户同意后从 GitHub 官方发布源下载并经 SHA-256 校验后接入，第三方组件适用其原开源协议。',
            },
            {
              text: '启动软件时可向 GitHub Releases（verylovefurry/RenNode-Studio）检查更新，用户可选择立即更新、稍后提醒或保留当前版本。',
            },
          ],
        },
        {
          id: 'svc-disclaimer',
          title: '免责声明与责任限制',
          paragraphs: [
            {
              text: '服务与软件按“现状”提供，不作适销性、特定用途适用性或不中断担保。用户应自行备份本地项目与源码。',
            },
            {
              text: '除法律强制规定或运营方故意及重大过失外，对于免费软件使用引发的间接损失或数据丢失，运营方不承担赔偿责任。',
            },
            {
              text: '素材商店采用通信销售中介模式，素材质量、权属合法性及交易纠纷的第一责任由对应卖家承担。',
              requires: 'assetStore',
            },
            {
              text: '云端协作服务可能因网络状况、服务器维护或故障而暂时延迟或中断。除运营方存在故意或重大过失外，运营方不对同步延迟或同时编辑冲突导致的修改内容丢失承担责任。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-changes-law',
          title: '条款修订与适用法律',
          paragraphs: [
            {
              text: '新功能上线或法规政策变更时，我们将在网站公布更新内容及生效日期。',
            },
            {
              text: '本条款受大韩民国法律管辖，并以韩文版作为解释基准。',
            },
          ],
        },
      ],
    },
    {
      id: 'software-license',
      shortTitle: '软件许可协议',
      title: 'RenNode Studio 软件许可协议',
      effectiveDate: '2026-12-09',
      summary:
        '规定免费版非商用与水印限制、买断付费永久商用授权、反篡改限制及第三方开源声明。',
      articles: [
        {
          id: 'lic-free',
          title: '免费版授权与非商用限制',
          paragraphs: [
            {
              text: '运营方授予用户永久免费使用 RenNode Studio Free 版 V1.0 核心编辑器功能的非独占、不可转让许可。',
            },
            {
              text: '使用免费版构建的作品将包含标题画面水印及六重取证标识元数据，仅可用于非商业用途。严禁任何形式的付费销售、赞助回馈解锁、广告变现等商业发行行为。',
            },
          ],
        },
        {
          id: 'lic-paid',
          title: 'Pro 与 Creator Edition 永久商用许可',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: '一次购买 Pro 或 Creator Edition 并获发有效许可证密钥后，用户可永久使用相应功能，并无水印地进行商业作品开发与发行。',
            },
            {
              text: '许可证密钥及离线验证证书仅限本人账号使用，不得转售、出租、转让或共享。',
            },
            {
              text: '自定义归档流加密打包（On/Off）仅向 Pro 及以上许可持有者开放。',
              requires: 'archiveEncryption',
            },
            {
              text: '多语言 .csv/.xlsx 管理、一键试玩版/DLC 分包及 Steam 成就节点仅向 Creator Edition 持有者开放。',
              requires: 'creatorTools',
            },
          ],
        },
        {
          id: 'lic-paid-refund',
          title: '付费许可退款限制',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: '鉴于数字软件授权属性，许可证密钥签发激活或已使用付费专属功能后，在适用法律允许范围内不支持无理由退款。',
            },
          ],
        },
        {
          id: 'lic-user-rights',
          title: '用户创作内容权属',
          paragraphs: [
            {
              text: '用户独立创作的剧本（.rpy）、界面配置及原创资源版权归用户本人所有，同时须遵守免费版非商用限制及第三方素材授权。',
            },
          ],
        },
        {
          id: 'lic-restrictions',
          title: '禁止逆向、绕过与篡改',
          paragraphs: [
            {
              text: '软件在导入阶段拦截已编译包（.exe, .rpa, .rpak, .rpi）、无源码 .rpyc 及反编译产物，用户不得绕过此限制或修改程序二进制与验证逻辑。',
            },
          ],
        },
        {
          id: 'lic-opensource',
          title: '第三方软件与 SDK 说明',
          paragraphs: [
            {
              text: '可选下载的 Ren’Py SDK 受其各自开源许可协议约束，且不包含在 RenNode Studio 安装包内。',
            },
            {
              text: '实时协作功能未使用任何外部开源库，由运营方自行实现。今后如引入 Yjs（MIT）等开源模块，将在 THIRD_PARTY_LICENSES 说明中公示相应许可证。',
              requires: 'cloudCollab',
            },
          ],
        },
      ],
    },
    {
      id: 'cloud-collab-terms',
      shortTitle: '云端与协作条款',
      title: '云端存储与实时协同编辑服务条款',
      requires: 'cloudCollab',
      effectiveDate: '2026-12-09',
      summary:
        '约定 Cloud Basic / Cloud Team 方案、团队邀请与成员管理、实时协同编辑、混合存储及云端数据处理规则。',
      articles: [
        {
          id: 'cld-plans',
          title: '方案及以房主为准的使用结构',
          paragraphs: [
            {
              text: '云端及实时协作服务是由已开通 Cloud Basic 或 Cloud Team 方案的账号创建云端项目、并以房主（项目所有者）身份使用的可选附加服务。目前方案通过运营方的正式授予流程开通；如开始提供付费订阅，将提前公告价格、结算周期及退订条件并写入本条款。应用顶部的实时协作按钮仅对已适用 Pro 及以上许可证的账号显示。',
            },
            {
              text: 'Cloud Basic 提供最多 20GB 存储空间、包括房主在内最多 2 名成员；Cloud Team 提供最多 60GB、最多 5 名成员。存储用量按房主拥有的全部云端项目的快照与素材文件合计计算，超出上限的上传将不予处理。',
            },
            {
              text: '仅房主需要开通方案。接受邀请的成员无论持有何种方案（包括 Free 方案），均无需另行开通云端方案即可参与该项目。',
            },
          ],
        },
        {
          id: 'cld-invite',
          title: '团队邀请与成员管理',
          paragraphs: [
            {
              text: '房主可通过应用顶部的实时协作按钮选择项目后，在协作设置界面输入被邀请用户的账号 ID 发送邀请。邀请会通过对方应用内的通知（铃铛）图标送达，对方可选择接受或拒绝。接受邀请之前无法访问项目内容。',
            },
            {
              text: '成员以编辑者权限修改项目内容与素材。房主可撤回待处理的邀请或移出成员，成员可随时退出项目。仅房主可删除云端项目。',
            },
            {
              text: '共同创作成果的著作权归属及使用条件依房主与成员之间的约定处理，运营方不介入团队内部的权利纠纷，亦不承担相关责任。',
            },
          ],
        },
        {
          id: 'cld-sync',
          title: '实时协同编辑与混合存储',
          paragraphs: [
            {
              text: '云端项目通过基于 WebSocket 的实时同步与按条目（节点、连线、脚本、项目设置）合并修改的方式减少同时编辑冲突，并在连接同一项目的成员之间共享光标位置、昵称及编辑者标记（软锁定）状态。',
            },
            {
              text: '项目修改会自动保存到云端，用户可按项目选择开启或关闭本地保存，在电脑上同时保留副本。多名成员同时修改同一条目时，较晚生效的修改可能优先，因此重要项目请开启本地保存或另行备份。',
            },
          ],
        },
        {
          id: 'cld-build',
          title: '云端 SDK 打包与保留期限',
          requires: 'cloudBuild',
          paragraphs: [
            {
              text: '本地构建不限次数；云端服务器构建（Android/macOS/Web）受月度配额限制（Basic 20 次/月，Team 60 次/月）。Cloudflare R2 存储的构建产物每项目保留最近 3 份或于生成 7 天后自动删除。',
            },
          ],
        },
        {
          id: 'cld-termination',
          title: '方案终止与云端数据处理',
          paragraphs: [
            {
              text: '房主的方案终止或降级后，将限制创建新的云端项目及邀请成员，超出变更后方案上限的上传可能不予处理。已创建的云端项目在运营方公告的宽限期内仍可查看并下载到本地，宽限期结束后云端数据可能被删除。',
            },
            {
              text: '房主删除云端项目后，该项目的云端快照、素材文件、成员参与及邀请信息将一并删除且无法恢复。成员如有需要，应通过本地保存功能保留副本。',
            },
          ],
        },
      ],
    },
    {
      id: 'local-ai-terms',
      shortTitle: '本地 AI 助手条款',
      title: '本地 AI 助手与匿名演出统计条款',
      requires: 'localAi',
      effectiveDate: '2026-12-09',
      summary:
        '明确 Zero-Text 原文不上云保证、Opt-in 统计授权与本地 AI 建议免责边界。',
      articles: [
        {
          id: 'ai-zerotext',
          title: 'Zero-Text 隐私原则',
          paragraphs: [
            {
              text: '剧本正文、角色设定与图像素材绝不上传至外部服务器或训练管线。轻量级本地 AI 助手仅在用户电脑本地运行。',
            },
          ],
        },
        {
          id: 'ai-optin',
          title: 'Opt-in 非识别统计与回报',
          paragraphs: [
            {
              text: '仅在用户明确开启同意（Opt-in）时，内置分类器方才上传不含正文的脱敏情境标签与演出频次统计，并为参与用户免费提供“剧本情感曲线报告”。可随时撤回同意。',
            },
          ],
        },
        {
          id: 'ai-disclaimer',
          title: 'AI 建议免责',
          paragraphs: [
            {
              text: 'AI 提供的校对与演出建议仅供参考，最终脚本审核与作品合规责任由用户承担。',
            },
          ],
        },
      ],
    },
    {
      id: 'asset-store-terms',
      shortTitle: '素材商店条款',
      title: 'RenNode 素材商店服务条款（许可·安全·结算）',
      requires: 'assetStore',
      effectiveDate: '2026-12-09',
      summary:
        '规定素材法律定义、标准许可、严禁涉性内容与外部链接、内置媒体预览器、信封加密与分成税务结构。',
      articles: [
        {
          id: 'ast-scope',
          title: '运营范围与素材法律定义',
          paragraphs: [
            {
              text: 'RenNode 素材商店不含自营游戏分发商店，与 RenNode Studio 工具结合面向韩国及全球用户统一运营。',
            },
            {
              text: '包括 GUI 预设、BGM/SFX、角色背景立绘及插件在内的全部素材，法律上统一界定为“通过通信销售中介提供的数字商品（含非独占使用许可）”。',
            },
          ],
        },
        {
          id: 'ast-content-ban',
          title: '严禁涉性元素与上架审核',
          paragraphs: [
            {
              text: '素材商店仅流通适合大众创作的健康素材，无论免费或付费，原则上严禁包含性描写、裸露、R-18 等性元素的素材上架与销售。',
            },
            {
              text: '经 AI 初筛、复核或举报核实存在涉性或侵权违规的，将不经预告立即下架并可能永久封停卖家账号。',
            },
          ],
        },
        {
          id: 'ast-license',
          title: '标准许可（允许·禁止·版权·退款）',
          paragraphs: [{ text: '购买或免费获取素材即获得如下统一的非独占、永久使用许可：' }],
          bullets: [
            {
              text: '允许：用于商业与非商业视觉小说项目，并可为适配项目进行尺寸、色调或格式调整。',
            },
            {
              text: '禁止：将素材原文件或修改件以独立文件/素材包形式复制、分享、再分发、转售或公开再上传，以及用于生成式 AI 模型训练或数据集构建。',
            },
            {
              text: '版权归属：著作权仍归原作者（卖家）所有，购买不转移著作权本身。',
            },
            {
              text: '退款限制：下载文件或签发解密密钥后，因数字商品特性不支持无理由退款。',
            },
          ],
        },
        {
          id: 'ast-links-media',
          title: '禁止外链、个人主页 SNS 链接与自带媒体预览器',
          paragraphs: [
            {
              text: '严禁在任何商品详情页内填写或暗示外部链接（含网址或引流坐标）。',
            },
            {
              text: '卖家可在个人资料页填写 SNS 链接：已知主流 SNS 无需审核即时生效，个人网站或未知域名链接须经运营方安全审核通过后方能展示。',
            },
            {
              text: '商品展示须使用平台内置媒体预览器：卖家上传试听/预览样本或直接裁剪商品指定片段后，系统自动识别扩展名并生成音频条、图片查看器或视频播放器。',
            },
          ],
        },
        {
          id: 'ast-security',
          title: '信封加密与客户端防御体系',
          paragraphs: [
            {
              text: '大文件通过 Cloudflare R2 等对象存储分发，Hostinger KVM 2 后端负责用户鉴权、购买权限校验与密钥下发。',
            },
            {
              text: '采用信封加密（Envelope Encryption）：存储层仅保存以单品 Asset Key 加密一次的文件（不按买家单独二次加密），后端仅向通过购买权限认证的客户端下发对应 Asset Key。',
            },
            {
              text: '原生客户端结合原生编译实施纯内存解密以减少明文落地，并分散嵌入 Base64 编码的防御性提示词注入警告。严禁任何绕过或提取尝试。',
            },
          ],
        },
        {
          id: 'ast-fees-tax',
          title: '上架费、平台抽成与税务结算结构',
          paragraphs: [
            {
              text: '免费与付费素材的上架费及保证金均为 0 元，通过限制新卖家同时待审槽位及 AI 初筛防止刷屏。',
            },
            {
              text: '平台佣金按商品原价计算：标准抽成 20%，商店独家上架优惠为 15%；PG 支付及跨境结算手续费另行扣除。',
            },
            {
              text: '因采取通信销售中介结构，韩国本地卖家结算不代扣代缴（无预扣税），扣除佣金与支付手续费后直接结算；卖家应自行申报纳税，平台按季度依法向韩国国税厅提交销售代理资料。',
            },
          ],
        },
      ],
    },
    {
      id: 'privacy-policy',
      shortTitle: '隐私政策',
      title: 'RenNode Studio 隐私政策',
      effectiveDate: '2026-12-09',
      summary:
        '说明当前上线功能所收集的信息范围、处理目的、保存期限与基础设施服务商。',
      articles: [
        {
          id: 'prv-items',
          title: '收集的信息范围',
          paragraphs: [
            {
              text: '浏览官网、查阅手册与下载 Windows 安装包无需登录；界面语言偏好仅保存在浏览器 localStorage 中。',
            },
          ],
          bullets: [
            {
              text: '[账号功能] 账号 ID、昵称（可选）、邮箱地址、邮箱验证记录、单向哈希处理的密码、使用方案与许可证状态、访问 IP 地址、User-Agent、电脑名称（应用登录时）、会话令牌哈希及安全审计日志。',
              requires: 'accounts',
            },
            {
              text: '[网站登录] 在网站登录时，会使用 1 个用于保持登录状态的必要 Cookie（rennode_sid，HttpOnly），不使用任何广告或分析用途的 Cookie。',
              requires: 'accounts',
            },
            {
              text: '[付费许可] 订单编号、方案代码、许可证密钥与离线证书签名记录。',
              requires: 'paidLicense',
            },
            {
              text: '[云端协作] 上传的项目快照与素材文件及其哈希、项目参与、邀请与通知记录，以及实时在线状态（是否在线、当前工作界面、光标位置、选中条目）。',
              requires: 'cloudCollab',
            },
            {
              text: '[本地 AI 统计] 仅在明确 Opt-in 授权后采集不含剧本正文的情境标签与演出频次统计。',
              requires: 'localAi',
            },
            {
              text: '[素材商店] 买家购买及密钥下发记录；卖家结算收款信息、主页 SNS 链接及法定季度国税厅销售代理申报资料。',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'prv-purpose',
          title: '信息使用目的',
          paragraphs: [{ text: '所收集的信息仅用于维持已开放服务的正常运行与安全防护：' }],
          bullets: [
            { text: '提供官方安装包及版本校验信息。' },
            { text: '识别会员，发送 6 位验证码、账号 ID 提示、临时密码及方案与许可证授予通知邮件，防范异常登录并进行安全审计。', requires: 'accounts' },
            { text: '核验付费许可与签发离线运行凭证。', requires: 'paidLicense' },
            { text: '同步云端项目、发送团队邀请通知，并按方案管理存储用量与成员人数。', requires: 'cloudCollab' },
            {
              text: '参与云端项目时，向同一项目的成员显示您的账号 ID 与昵称（如已设置）、在线状态、光标位置及选中条目。',
              requires: 'cloudCollab',
            },
            { text: '核验素材权限、下发信封密钥、执行卖家结算及履行法定季度税务报备义务。', requires: 'assetStore' },
          ],
        },
        {
          id: 'prv-retention',
          title: '保存期限与销毁',
          paragraphs: [{ text: '在目的达成后除法定保存期外将及时删除：' }],
          bullets: [
            { text: '邮箱验证码于 10 分钟后过期或使用后立即失效。', requires: 'accounts' },
            { text: '登录会话：网站 14 天、应用 90 天后失效；退出登录时删除该会话，重置密码时删除全部会话，修改密码时删除当前设备以外的其他会话。', requires: 'accounts' },
            { text: 'Cloudflare R2 云构建产物按每项目保留最近 3 份或 7 天后自动删除。', requires: 'cloudBuild' },
            { text: '交易及销售代理结算记录依法最长保存 5 年。', requires: 'assetStore' },
            {
              text: '实时在线状态（光标位置、选中条目等）：仅在服务器内存中处理，断开连接后立即销毁。',
              requires: 'cloudCollab',
            },
            {
              text: '云端项目数据（快照与素材文件）：房主删除项目后立即删除；方案终止时于宽限期届满后删除。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-infrastructure',
          title: '委托处理与基础设施',
          paragraphs: [{ text: '当前架构可能涉及以下技术基础设施：' }],
          bullets: [
            { text: 'GitHub Releases API（官方安装包及 Ren’Py SDK 发布信息）。' },
            { text: '邮件发送（Brevo）：发送注册验证码、账号 ID 提示、临时密码及方案与许可证授予通知邮件。', requires: 'accounts' },
            { text: 'Hostinger KVM 2 与 PostgreSQL（账号、会话及服务元数据）。', requires: 'accounts' },
            { text: 'Cloudflare R2（加密素材与构建文件分发）。', requires: 'assetStore' },
            {
              text: 'Hostinger KVM 2 服务器存储：保存云端项目快照与素材文件（如迁移至 Cloudflare R2 等其他存储，将提前公告）。',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-rights',
          title: '用户权利与联系方式',
          paragraphs: [
            {
              text: '您可随时查询、更正个人信息，修改密码并申请注销账号。网站语言设置可在浏览器存储中清除，登录 Cookie 可通过退出登录或浏览器设置删除。',
            },
            {
              text: '如有隐私或条款相关咨询及注销账号申请，请发送邮件至 support@rennode.com。',
            },
          ],
        },
      ],
    },
  ],
};
