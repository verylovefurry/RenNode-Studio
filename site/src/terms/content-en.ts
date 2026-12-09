import type { TermsLocaleBundle } from './types';

export const TERMS_EN: TermsLocaleBundle = {
  ui: {
    htmlLang: 'en',
    pageTitle: 'Terms and Policies - RenNode Studio',
    pageDesc:
      'Terms of Service, Software License, Privacy Policy, and feature-specific policies currently active in RenNode Studio.',
    skipToContent: 'Skip to content',
    navAriaLabel: 'Primary navigation',
    homeAriaLabel: 'RenNode Studio home',
    langSelectAria: 'Select language',
    menuToggleAria: 'Toggle navigation menu',
    navProduct: 'Product',
    navDownload: 'Download',
    navPricing: 'Pricing',
    navManual: 'User Guide',
    navTerms: 'Terms',
    tocToggleLabel: 'Policy Index',
    tocHeading: 'Policy Documents',
    tocDocsLabel: 'Documents',
    tocArticlesLabel: 'Articles',
    docCountLabel: 'articles',
    effectiveLabel: 'Effective',
    printBtn: 'Print / Save PDF',
    governingNotice:
      'These terms apply globally including South Korea. In the event of any discrepancy between translations, the Korean version prevails.',
    featureScopeNote:
      'Only clauses covering currently released features are shown. Policies for upcoming capabilities (paid checkout, cloud builds, local AI assistant, and asset store) appear automatically when those features ship in both the app and server.',
    footerLangsAria: 'Supported language shortcuts',
    footerNote:
      'RenNode Studio legal notice page. Displayed clauses strictly reflect currently shipped features and update alongside future releases.',
    footerContact: 'Contact',
    footerSdkNote:
      'The Ren’Py SDK is not bundled inside the app and is downloaded optionally from official GitHub releases.',
    backToTop: 'Back to top',
  },
  docs: [
    {
      id: 'service-terms',
      shortTitle: 'Terms of Service',
      title: 'RenNode Studio Terms of Service',
      effectiveDate: '2026-12-09',
      summary:
        'Defines the rules, rights, and obligations governing use of the RenNode Studio website, Windows native editor, and active online services.',
      articles: [
        {
          id: 'svc-purpose',
          title: 'Scope and Application',
          paragraphs: [
            {
              text: 'These Terms govern your access to and use of the RenNode Studio Windows desktop application (the "Software"), official website, and associated online features (collectively, the "Service") operated globally, including in South Korea.',
            },
            {
              text: 'No standalone game distribution storefront or consumer game launcher is operated under this Service; these Terms cover the authoring tool and its supporting ecosystem features only.',
            },
          ],
        },
        {
          id: 'svc-definitions',
          title: 'Definitions',
          paragraphs: [{ text: 'For the purposes of these Terms:' }],
          bullets: [
            {
              text: '"Software" means the C++20/Win32/Direct2D native RenNode Studio editor and bundled utilities such as RenNodeInspector.',
            },
            {
              text: '"Project" means Ren’Py (.rpy) scripts, configuration files, and project assets authored, edited, imported, or exported by a user.',
            },
            {
              text: '"Account" means a user account registered through email verification on the website or inside the desktop application.',
              requires: 'accounts',
            },
            {
              text: '"Paid License" means a perpetual Pro or Creator Edition license granted after a one-time purchase or authorized issuance.',
              requires: 'paidLicense',
            },
            {
              text: '"Cloud Collaboration" means the optional add-on, provided through the Cloud Basic or Cloud Team plan, that offers cloud project storage, real-time co-editing, and team invitations.',
              requires: 'cloudCollab',
            },
            {
              text: '"Asset Store" means the intermediary digital marketplace where creators list and sell assets under non-exclusive usage licenses.',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'svc-account',
          title: 'Accounts and Security',
          requires: 'accounts',
          paragraphs: [
            {
              text: 'You may create an Account using a valid email address verified with a 6-digit code, a conforming username, and a password.',
            },
            {
              text: 'You are responsible for safeguarding your password and session credentials. Using another person’s email or registering false information may result in suspension or termination.',
            },
            {
              text: 'If you sign in using a temporary password issued during password recovery, you must immediately set a new password.',
            },
          ],
        },
        {
          id: 'svc-prohibited',
          title: 'Prohibited Conduct',
          paragraphs: [{ text: 'When using the Service or Software, you must not:' }],
          bullets: [
            {
              text: 'Bypass or attempt to defeat reverse-import protections against compiled game executables (.exe), archives (.rpa/.rpak/.rpi), sourceless .rpyc files, or decompiled third-party works.',
            },
            {
              text: 'Remove, strip, or tamper with Free edition watermarks or forensic identification markers (steganography, PNG chunks, metadata), or distribute Free builds commercially.',
            },
            {
              text: 'Abuse API rate limits, spoof authentication, hijack sessions, or upload malicious payloads to the Service.',
              requires: 'accounts',
            },
            {
              text: 'Reverse engineer, extract, or circumvent memory-only decryption, envelope encryption key issuance, or embedded defensive security checks.',
              requires: 'assetStore',
            },
            {
              text: 'Upload assets containing sexual content or infringing third-party intellectual property, or place external links/coordinates inside product listing pages.',
              requires: 'assetStore',
            },
            {
              text: 'Repeatedly sending unwanted collaboration invitations, or uploading infringing material, malicious files, or files unrelated to the project to cloud storage.',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-sdk-updates',
          title: 'External SDK Integration and Updates',
          paragraphs: [
            {
              text: 'The Software does not bundle the Ren’Py SDK. Upon your consent, it links and downloads official Ren’Py releases from GitHub after SHA-256 verification. Third-party SDK licenses apply separately.',
            },
            {
              text: 'The Software checks GitHub Releases (verylovefurry/RenNode-Studio) on startup and lets you choose to update now, remind later, or stay on the current version.',
            },
          ],
        },
        {
          id: 'svc-disclaimer',
          title: 'Disclaimers and Limitation of Liability',
          paragraphs: [
            {
              text: 'The Service and Software are provided "as is" without warranties of merchantability, fitness for a particular purpose, or uninterrupted operation. Users remain responsible for maintaining backups of their projects.',
            },
            {
              text: 'Except in cases of willful misconduct or gross negligence where prohibited by applicable law, the operator is not liable for indirect, incidental, or consequential damages arising from free use of the Software.',
            },
            {
              text: 'As a mail-order intermediary marketplace, the Asset Store is not the merchant of record for seller-uploaded assets; sellers bear primary responsibility for asset quality, ownership, and copyright compliance.',
              requires: 'assetStore',
            },
            {
              text: 'Cloud Collaboration may be temporarily delayed or interrupted by network conditions, server maintenance, or outages. Except in cases of willful misconduct or gross negligence, the operator is not liable for lost changes caused by sync delays or simultaneous-editing conflicts.',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'svc-changes-law',
          title: 'Amendments and Governing Law',
          paragraphs: [
            {
              text: 'Whenever new features ship or applicable laws change, we update these Terms and publish the effective date on the website.',
            },
            {
              text: 'These Terms are governed by the laws of the Republic of Korea, and the Korean text prevails over translations.',
            },
          ],
        },
      ],
    },
    {
      id: 'software-license',
      shortTitle: 'Software License',
      title: 'RenNode Studio Software License Agreement',
      effectiveDate: '2026-12-09',
      summary:
        'Covers Free non-commercial licensing, watermark rules, paid perpetual commercial grants, anti-tamper restrictions, and third-party SDK notices.',
      articles: [
        {
          id: 'lic-free',
          title: 'Free Edition Grant and Non-Commercial Restriction',
          paragraphs: [
            {
              text: 'You are granted a free, perpetual, non-exclusive, non-transferable license to use the V1.0 core editor features of RenNode Studio Free edition.',
            },
            {
              text: 'Builds exported with the Free edition include a title-screen watermark and 6-layer forensic markers and may only be distributed strictly for non-commercial purposes. Paid sales, paywalled rewards, ad monetization, and all other commercial uses are prohibited.',
            },
          ],
        },
        {
          id: 'lic-paid',
          title: 'Pro and Creator Edition Perpetual Commercial License',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: 'Upon purchasing a one-time Pro or Creator Edition license and receiving a valid license key, you gain a perpetual right to create and distribute commercial works without the Free edition watermark.',
            },
            {
              text: 'Issued license keys and offline verification certificates belong solely to your account and may not be resold, rented, transferred, or shared.',
            },
            {
              text: 'Custom archive stream encryption (On/Off) is exclusive to Pro and Creator Edition license holders.',
              requires: 'archiveEncryption',
            },
            {
              text: 'The .csv/.xlsx localization manager, one-click demo/DLC multi-packager, and Steam SDK achievement nodes are exclusive to Creator Edition holders.',
              requires: 'creatorTools',
            },
          ],
        },
        {
          id: 'lic-paid-refund',
          title: 'Paid License Refund Restrictions',
          requires: 'paidLicense',
          paragraphs: [
            {
              text: 'Because paid licenses are digital software entitlements, once a license key has been issued and activated or paid-only build features have been used, voluntary refunds for change of mind are restricted as permitted by applicable law.',
            },
          ],
        },
        {
          id: 'lic-user-rights',
          title: 'Ownership of User Projects',
          paragraphs: [
            {
              text: 'You retain full copyright to original scripts (.rpy), layouts, and original resources you author with the Software, subject to Free non-commercial limits and any third-party asset licenses you use.',
            },
          ],
        },
        {
          id: 'lic-restrictions',
          title: 'Anti-Reverse-Engineering and Tamper Guardrails',
          paragraphs: [
            {
              text: 'To protect creators, the Software blocks importing compiled packages (.exe, .rpa, .rpak, .rpi), standalone .rpyc without source .rpy, and decompiled artifacts. You must not circumvent these protections or alter watermark verification.',
            },
          ],
        },
        {
          id: 'lic-opensource',
          title: 'Third-Party Software and SDKs',
          paragraphs: [
            {
              text: 'The optionally downloaded Ren’Py SDK remains subject to its own open-source licenses and is not bundled inside the RenNode Studio installer.',
            },
            {
              text: 'Real-time collaboration is implemented in-house without external open-source libraries. If open-source modules such as Yjs (MIT) are adopted later, their licenses will be disclosed in the THIRD_PARTY_LICENSES notice.',
              requires: 'cloudCollab',
            },
          ],
        },
      ],
    },
    {
      id: 'cloud-collab-terms',
      shortTitle: 'Cloud & Collaboration',
      title: 'Cloud Storage & Real-Time Collaboration Terms',
      requires: 'cloudCollab',
      effectiveDate: '2026-12-09',
      summary:
        'Terms for Cloud Basic / Cloud Team plans, team invitations and membership, real-time co-editing, hybrid storage, and handling of cloud data.',
      articles: [
        {
          id: 'cld-plans',
          title: 'Plans and Host-Based Usage',
          paragraphs: [
            {
              text: 'Cloud Collaboration is an optional add-on used by an account with a Cloud Basic or Cloud Team plan, which creates cloud projects as their owner (host). Plans are currently applied through the operator’s official grant process; if paid subscriptions are introduced, pricing, billing cycles, and cancellation terms will be announced in advance and added to these terms. The Realtime Collaboration button at the top of the app appears only for accounts with a Pro or higher license.',
            },
            {
              text: 'Cloud Basic provides up to 20 GB of storage and up to 2 members including the host; Cloud Team provides up to 60 GB and up to 5 members. Storage is calculated as the total of snapshots and asset files across all cloud projects owned by the host, and uploads exceeding the limit are rejected.',
            },
            {
              text: 'Only the host needs a plan. Invited members who accept may join the project on any plan, including Free, without a separate cloud plan.',
            },
          ],
        },
        {
          id: 'cld-invite',
          title: 'Team Invitations and Membership',
          paragraphs: [
            {
              text: 'After choosing a project from the Realtime Collaboration button, the host can invite a user by entering their user ID in the collaboration settings. The invitation is delivered through the invitee’s in-app notification (bell) icon, and the invitee may accept or decline it. Project contents are not accessible before the invitation is accepted.',
            },
            {
              text: 'Members have editor permissions and can modify project contents and assets. The host can revoke pending invitations or remove members, and members may leave a project at any time. Only the host can delete a cloud project.',
            },
            {
              text: 'Copyright ownership and usage terms for work created together are governed by agreement between the host and members; the operator does not intervene in, and is not responsible for, rights disputes within a team.',
            },
          ],
        },
        {
          id: 'cld-sync',
          title: 'Real-Time Co-Editing and Hybrid Storage',
          paragraphs: [
            {
              text: 'Cloud projects use WebSocket-based real-time sync and item-level change merging (nodes, connections, scripts, and project settings) to reduce editing conflicts, and share cursor positions, nicknames, and soft-lock editing status among members connected to the same project.',
            },
            {
              text: 'Project changes are saved to the cloud automatically, and you can turn local save On/Off per project to keep a copy on your PC. When several members edit the same item at the same time, the change applied last may take precedence, so keep local save on or make separate backups for important projects.',
            },
          ],
        },
        {
          id: 'cld-build',
          title: 'Cloud SDK Builds and Retention',
          requires: 'cloudBuild',
          paragraphs: [
            {
              text: 'Local PC builds are unlimited. Server-side cloud builds (Android, macOS, Web) are subject to monthly quotas (20/month for Basic, 60/month for Team). Build artifacts stored in Cloudflare R2 are automatically deleted after keeping the latest 3 builds or after 7 days.',
            },
          ],
        },
        {
          id: 'cld-termination',
          title: 'Plan Expiry and Cloud Data',
          paragraphs: [
            {
              text: 'If the host’s plan ends or is downgraded, creating new cloud projects and inviting members is restricted, and uploads exceeding the new plan’s limits may be rejected. Existing cloud projects remain viewable and downloadable locally during a grace period announced by the operator, after which cloud data may be deleted.',
            },
            {
              text: 'When the host deletes a cloud project, its cloud snapshots, asset files, and membership and invitation records are deleted together and cannot be recovered. Members should keep a copy with local save if needed.',
            },
          ],
        },
      ],
    },
    {
      id: 'local-ai-terms',
      shortTitle: 'Local AI Assistant',
      title: 'Local AI Assistant & Anonymous Telemetry Terms',
      requires: 'localAi',
      effectiveDate: '2026-12-09',
      summary:
        'Governs Zero-Text privacy guarantees, opt-in non-identifying staging metrics, and local open-source model inference.',
      articles: [
        {
          id: 'ai-zerotext',
          title: 'Zero-Text Privacy Principle',
          paragraphs: [
            {
              text: 'Raw story text, character dialogue, and project assets are never transmitted to external servers or training pipelines. Local AI assistance runs strictly on your own device using an optional downloaded lightweight model.',
            },
          ],
        },
        {
          id: 'ai-optin',
          title: 'Opt-In Non-Identifying Staging Telemetry',
          paragraphs: [
            {
              text: 'Only if you explicitly opt in, a lightweight local classifier converts scene context into non-identifying mood tags and staging frequency counts to generate a free Story Pacing Curve Report. You may opt out at any time.',
            },
          ],
        },
        {
          id: 'ai-disclaimer',
          title: 'AI Suggestions Disclaimer',
          paragraphs: [
            {
              text: 'Terminology QA, pacing alerts, and manual tips generated by the local AI are advisory only; final review and creative decisions remain your responsibility.',
            },
          ],
        },
      ],
    },
    {
      id: 'asset-store-terms',
      shortTitle: 'Asset Store Terms',
      title: 'RenNode Asset Store Terms (License, Security & Settlement)',
      requires: 'assetStore',
      effectiveDate: '2026-12-09',
      summary:
        'Covers legal classification of assets, standard usage license, strict ban on sexual content and external links, in-house media viewer, envelope encryption, fees, and intermediary tax settlement.',
      articles: [
        {
          id: 'ast-scope',
          title: 'Global Scope and Legal Definition of Assets',
          paragraphs: [
            {
              text: 'Excluding any standalone game storefront, the RenNode Asset Store operates as a single global marketplace (including South Korea) integrated with RenNode Studio.',
            },
            {
              text: 'All listed assets (including GUI presets, BGM/SFX, character and background art, and plugins) are legally classified uniformly as "Digital Goods via Mail-Order Intermediary Services (including a non-exclusive usage license)."',
            },
            {
              text: 'The operator acts solely as a marketplace intermediary providing listing, security, key issuance, and payment infrastructure, and is not the direct seller of third-party assets.',
            },
          ],
        },
        {
          id: 'ast-content-ban',
          title: 'Strict Prohibition of Sexual Content',
          paragraphs: [
            {
              text: 'Only non-sexual assets suitable for general creative use are permitted. Any asset containing sexual elements (sexual depictions, nudity, R-18/adult elements, or equivalent themes) is strictly prohibited from registration or sale, whether free or paid.',
            },
            {
              text: 'Items flagged by primary AI screening or post-listing review for sexual content, copyright infringement, or security risks will be removed immediately without prior notice, and repeat offenders face permanent account suspension.',
            },
          ],
        },
        {
          id: 'ast-license',
          title: 'Standard Asset License (Allowed, Prohibited, Ownership & Refunds)',
          paragraphs: [
            {
              text: 'Acquiring a free or paid asset grants a non-exclusive, perpetual usage license subject to the following uniform rules:',
            },
          ],
          bullets: [
            {
              text: 'Permitted: Use in both commercial and non-commercial visual novel projects, including resizing, recoloring, or adapting assets for integration into your project.',
            },
            {
              text: 'Prohibited: Copying, sharing, redistributing, reselling, or publicly re-uploading raw or modified assets as standalone files or asset packs, as well as using assets for generative AI model training or dataset creation.',
            },
            {
              text: 'Copyright: All copyright and intellectual property remain with the original creator (seller); purchase does not transfer underlying copyright ownership.',
            },
            {
              text: 'No Refund After Download/Key Issuance: Because assets are digital goods, refunds for change of mind are unavailable once file download or decryption key issuance has occurred, except where irreconcilable technical defects require relief under law.',
            },
          ],
        },
        {
          id: 'ast-links-media',
          title: 'External Link Ban, Profile SNS Links & Built-In Media Viewer',
          paragraphs: [
            {
              text: 'External URLs or off-platform link coordinates are strictly prohibited inside all asset product pages.',
            },
            {
              text: 'Instead, creators may add SNS links on their Seller Profile: recognized major SNS platforms apply immediately without review, while personal websites or unrecognized links undergo safety review before appearing.',
            },
            {
              text: 'Product pages use our built-in Media Viewer. Uploading preview samples or cropping a preview slice directly from the asset automatically detects file extensions to render an audio player bar, image viewer, or video viewer.',
            },
          ],
        },
        {
          id: 'ast-security',
          title: 'Envelope Encryption and Client Security',
          paragraphs: [
            {
              text: 'Large asset files are distributed via cloud object storage such as Cloudflare R2, while the Hostinger KVM 2 backend manages user authentication, purchase entitlement verification, and asset key issuance.',
            },
            {
              text: 'Under Envelope Encryption, storage holds files encrypted once with a per-asset key (per-buyer re-encryption is not applied), and the backend issues that asset key only to users whose acquisition entitlement is verified.',
            },
            {
              text: 'The native client performs memory-only decryption with native compilation to minimize plaintext file exposure, and distributes Base64-encoded defensive prompt-injection warnings against automated extraction. Circumventing or tampering with these protections is prohibited.',
            },
          ],
        },
        {
          id: 'ast-fees-tax',
          title: 'Listing Fees, Commission Rates & Tax Settlement',
          paragraphs: [
            {
              text: 'Listing fees and security deposits are ₩0 ($0) for both free and paid assets. Spam prevention relies on concurrent review-queue slot limits for new sellers combined with AI initial screening.',
            },
            {
              text: 'Platform commission is calculated on the base retail price at 20% standard, or 15% for exclusive Asset Store listings. Payment gateway (PG) and cross-border payment processing fees are deducted separately.',
            },
            {
              text: 'Because the platform operates as a mail-order intermediary, domestic Korean payouts do not withhold income tax at source; sellers receive net proceeds after platform and payment fees and report income directly, while the platform submits quarterly sales-intermediary reports to the National Tax Service (NTS) as required by law.',
            },
          ],
        },
      ],
    },
    {
      id: 'privacy-policy',
      shortTitle: 'Privacy Policy',
      title: 'RenNode Studio Privacy Policy',
      effectiveDate: '2026-12-09',
      summary:
        'Explains what data we collect across active features, why we process it, retention periods, and third-party processors.',
      articles: [
        {
          id: 'prv-items',
          title: 'Information We Collect',
          paragraphs: [
            {
              text: 'You can browse the RenNode Studio website, read the manual, and download the Windows installer without signing in. Your selected language preference is stored locally in browser localStorage.',
            },
          ],
          bullets: [
            {
              text: '[Accounts] User ID, nickname (optional), email address, email verification history, one-way hashed password, plan and license status, IP address, User-Agent, PC name (app sign-in), session token hashes, and security audit logs.',
              requires: 'accounts',
            },
            {
              text: '[Website Sign-In] When you sign in on the website, one essential cookie (rennode_sid, HttpOnly) keeps you signed in; no advertising or analytics cookies are used.',
              requires: 'accounts',
            },
            {
              text: '[Paid Licenses] Order reference, plan code, issued license key, and offline certificate metadata.',
              requires: 'paidLicense',
            },
            {
              text: '[Cloud Collaboration] Uploaded project snapshots and asset files with their hashes, project membership, invitation and notification records, and live presence (online status, current screen, cursor position, and selected item).',
              requires: 'cloudCollab',
            },
            {
              text: '[Local AI Telemetry] Only when explicitly opted in: non-identifying mood tags and staging frequency counts (Zero-Text, never raw scripts).',
              requires: 'localAi',
            },
            {
              text: '[Asset Store] Purchase & key-issuance logs for buyers; payout destination details, profile SNS links, and statutory quarterly NTS sales-intermediary reporting fields for sellers.',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'prv-purpose',
          title: 'How We Use Information',
          paragraphs: [
            {
              text: 'Collected data is strictly limited to operating the active capabilities of the Service:',
            },
          ],
          bullets: [
            {
              text: 'Delivering official installer binaries and release metadata.',
            },
            {
              text: 'Identifying members, sending 6-digit verification codes, user ID reminders, temporary passwords, and plan or license grant notices, and preventing unauthorized sign-ins.',
              requires: 'accounts',
            },
            {
              text: 'Issuing and verifying paid licenses and offline certificates.',
              requires: 'paidLicense',
            },
            {
              text: 'Synchronizing cloud projects, delivering team invitation notifications, and managing storage and member limits per plan.',
              requires: 'cloudCollab',
            },
            {
              text: 'Showing your user ID and nickname (if set), online status, cursor position, and selected item to members of the same cloud project.',
              requires: 'cloudCollab',
            },
            {
              text: 'Authenticating asset entitlements, issuing envelope decryption keys, processing seller settlements, and filing statutory quarterly tax intermediary reports.',
              requires: 'assetStore',
            },
          ],
        },
        {
          id: 'prv-retention',
          title: 'Retention and Deletion',
          paragraphs: [
            {
              text: 'Personal data is deleted promptly once its purpose is fulfilled, except where statutory retention applies under e-commerce or tax laws.',
            },
          ],
          bullets: [
            {
              text: 'Email verification codes expire after 10 minutes or immediately upon use.',
              requires: 'accounts',
            },
            {
              text: 'Sign-in sessions expire after 14 days (web) or 90 days (app). Signing out deletes that session, a password reset deletes all sessions, and a password change deletes every session except the current device.',
              requires: 'accounts',
            },
            {
              text: 'Cloud build artifacts in Cloudflare R2 are deleted automatically after 3 builds or 7 days.',
              requires: 'cloudBuild',
            },
            {
              text: 'Commerce, license, and seller settlement records are retained for up to 5 years where required by statutory law.',
              requires: 'assetStore',
            },
            {
              text: 'Live presence (cursor position, selected items, etc.) is processed only in server memory and discarded as soon as you disconnect.',
              requires: 'cloudCollab',
            },
            {
              text: 'Cloud project data (snapshots and asset files) is deleted immediately when the host deletes the project, or after the grace period when a plan ends.',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-infrastructure',
          title: 'Processors and Infrastructure',
          paragraphs: [
            {
              text: 'Active infrastructure components may include:',
            },
          ],
          bullets: [
            {
              text: 'GitHub Releases API for official installer and optional Ren’Py SDK metadata.',
            },
            {
              text: 'Transactional email delivery (Brevo) for signup codes, user ID reminders, temporary passwords, and plan or license grant notices.',
              requires: 'accounts',
            },
            {
              text: 'Hostinger KVM 2 server and PostgreSQL for authentication, sessions, licenses, and service metadata.',
              requires: 'accounts',
            },
            {
              text: 'Cloudflare R2 for encrypted asset delivery and cloud build artifacts.',
              requires: 'assetStore',
            },
            {
              text: 'Hostinger KVM 2 server storage for cloud project snapshots and asset files (any move to other storage such as Cloudflare R2 will be announced in advance).',
              requires: 'cloudCollab',
            },
          ],
        },
        {
          id: 'prv-rights',
          title: 'Your Rights and Contact',
          paragraphs: [
            {
              text: 'You may view or correct your information, change your password, and request deletion of your account at any time. You can clear the website language setting from browser storage and the sign-in cookie by signing out or through your browser settings.',
            },
            {
              text: 'For privacy or terms inquiries and account deletion requests, please email support@rennode.com.',
            },
          ],
        },
      ],
    },
  ],
};
