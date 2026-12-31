import type {SidebarsConfig} from '@docusaurus/plugin-content-docs';

const sidebars: SidebarsConfig = {
  docs: [
    'intro',
    'getting-started',
    {type: 'link', label: 'Compatibility', href: '/compatibility'}, // phones show this list before the site's own menu
    {
      type: 'category',
      label: 'Architecture',
      collapsed: false,
      items: ['architecture/overview', 'architecture/frame', 'architecture/time', 'architecture/memory'],
    },
    {
      type: 'category',
      label: 'CPU emulation',
      collapsed: false,
      items: ['processors/m68k', 'processors/finding-code', 'processors/changing-code', 'processors/z80'],
    },
    {
      type: 'category',
      label: 'Video and audio',
      collapsed: false,
      items: ['video/vdp', 'video/drawing', 'sound'],
    },
    'speed',
    'results',
    'testing',
    'test-tools',
    'meters',
    'known-gaps',
    'building',
    'glossary',
  ],
};

export default sidebars;
