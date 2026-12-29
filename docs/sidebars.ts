import type {SidebarsConfig} from '@docusaurus/plugin-content-docs';

const sidebars: SidebarsConfig = {
  docs: [
    'intro',
    'getting-started',
    {
      type: 'category',
      label: 'Architecture',
      collapsed: false,
      items: ['architecture/overview', 'architecture/frame', 'architecture/time', 'architecture/memory'],
    },
    {
      type: 'category',
      label: 'The processors',
      collapsed: false,
      items: ['processors/m68k', 'processors/finding-code', 'processors/changing-code', 'processors/z80'],
    },
    {
      type: 'category',
      label: 'Picture and sound',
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
