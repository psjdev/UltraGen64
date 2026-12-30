import {themes as prismThemes} from 'prism-react-renderer';
import type {Config} from '@docusaurus/types';
import type * as Preset from '@docusaurus/preset-classic';
import diagrams from './src/plugins/diagrams.mjs';

const REPO = 'https://github.com/psjdev/UltraGen64';
// Links to the repository lead nowhere for visitors as long as it is private. .github/workflows/docs.yml says when it is public.
const REPO_IS_PUBLIC = process.env.REPO_IS_PUBLIC === 'true';

// Where the site will be: docs.yml sets SITE_URL for GitHub Pages, where it lies in a folder; Vercel sets the other one.
const host = process.env.VERCEL_PROJECT_PRODUCTION_URL;
const site = new URL(process.env.SITE_URL || (host ? `https://${host}/` : 'http://localhost:3000/'));

const config: Config = {
  title: 'UltraGen64',
  tagline: "A Genesis emulator written for the Nintendo 64's own chips",
  favicon: 'img/logo.svg',
  url: site.origin,
  baseUrl: site.pathname,
  future: {v4: true, faster: false},
  onBrokenLinks: 'throw',
  onBrokenAnchors: 'throw',
  markdown: {hooks: {onBrokenMarkdownLinks: 'throw', onBrokenMarkdownImages: 'throw'}},
  i18n: {defaultLocale: 'en', locales: ['en']},

  presets: [
    [
      'classic',
      {
        docs: {
          path: 'content',
          routeBasePath: 'docs',
          sidebarPath: './sidebars.ts',
          beforeDefaultRemarkPlugins: [diagrams],
          editUrl: REPO_IS_PUBLIC ? `${REPO}/edit/main/docs/` : undefined,
        },
        blog: false,
        theme: {
          customCss: [
            '@fontsource/ibm-plex-sans/latin-400.css',
            '@fontsource/ibm-plex-sans/latin-400-italic.css',
            '@fontsource/ibm-plex-sans/latin-600.css',
            '@fontsource/kanit/latin-600.css',
            '@fontsource/kanit/latin-700-italic.css',
            '@fontsource/kanit/latin-800-italic.css',
            '@fontsource/ibm-plex-mono/latin-400.css',
            './src/css/custom.css',
          ].map((file) => (file.startsWith('@') ? require.resolve(file) : file)),
        },
      } satisfies Preset.Options,
    ],
  ],

  themeConfig: {
    colorMode: {respectPrefersColorScheme: true},
    announcementBar: {
      id: 'in-development',
      content: 'UltraGen64 is in development. 0.2.6 is an early version, and no game is ready yet.',
      backgroundColor: '#ffc21a',
      textColor: '#0b0b0e',
      isCloseable: false,
    },
    docs: {sidebar: {hideable: true}},
    navbar: {
      title: 'UltraGen64',
      logo: {alt: '', src: 'img/logo.svg'},
      items: [
        {type: 'docSidebar', sidebarId: 'docs', label: 'Documentation', position: 'left'},
        {to: '/docs/architecture/overview', label: 'Architecture', position: 'left'},
        {to: '/compatibility', label: 'Compatibility', position: 'left'},
        {to: '/docs/results', label: 'Results', position: 'left'},
        ...(REPO_IS_PUBLIC ? [{href: REPO, label: 'GitHub', position: 'right' as const}] : []),
      ],
    },
    footer: {
      copyright:
        'UltraGen64 is free software under the GPL-3.0. No games are included. Genesis, Mega Drive and Nintendo 64 are trademarks of their owners, who have no part in this project.',
    },
    prism: {
      theme: prismThemes.github,
      darkTheme: prismThemes.dracula,
      additionalLanguages: ['bash', 'c', 'armasm'],
    },
  } satisfies Preset.ThemeConfig,
};

export default config;
