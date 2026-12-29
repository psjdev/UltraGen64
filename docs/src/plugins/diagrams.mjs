// Draws the ```mermaid blocks with Pele while the site is built, so that pages carry plain SVG and no drawing code.
//
//   ```mermaid title="What it shows"
//
// Each diagram is laid out twice, for a wide and for a narrow screen; <Diagram> shows the one that fits. A mistake in a
// diagram stops the build.
import {createRequire} from 'node:module';
import * as fontkit from 'fontkit';
import {render} from 'pele';

const require = createRequire(import.meta.url);
const WIDE = 760;
const NARROW = 340;
const TURN = 930; // wider than this the text would get too small: such a diagram runs from top to bottom instead
const BOLD = 1;
const MONO = 4;

// The text is measured with the fonts that the site shows (src/css/custom.css), or labels would not fit their boxes.
const font = (name) => fontkit.openSync(require.resolve(`@fontsource/${name}.woff`));
const sans = font('ibm-plex-sans/files/ibm-plex-sans-latin-400-normal');
const bold = font('ibm-plex-sans/files/ibm-plex-sans-latin-600-normal');
const mono = font('ibm-plex-mono/files/ibm-plex-mono-latin-400-normal');
const measurer = {
  width(text, size, style) {
    const f = style & MONO ? mono : style & BOLD ? bold : sans;
    return (f.layout(text).advanceWidth / f.unitsPerEm) * size;
  },
};

const attribute = (name, value) => ({type: 'mdxJsxAttribute', name, value});

export default function diagrams() {
  return (tree, file) => {
    let count = 0;
    const draw = (node) => {
      const title = /title="([^"]*)"/.exec(node.meta ?? '')?.[1];
      if (!title) file.fail('a diagram needs a title="..."', node);
      count += 1;
      const at = (maxWidth, id) => {
        try {
          const options = {measurer, maxWidth, fontSize: 15, idPrefix: `d${count}${id}`};
          const drawn = render(node.value, options);
          if (maxWidth < WIDE || drawn.width <= TURN) return drawn.svg;
          return render(node.value, {...options, directionBreakpoint: WIDE + 1}).svg;
        } catch (error) {
          return file.fail(`diagram "${title}": ${error.message}`, node);
        }
      };
      return {
        type: 'mdxJsxFlowElement',
        name: 'Diagram',
        attributes: [attribute('title', title), attribute('wide', at(WIDE, 'w')), attribute('narrow', at(NARROW, 'n'))],
        children: [],
      };
    };
    const walk = (parent) => {
      parent.children.forEach((node, i) => {
        if (node.type === 'code' && node.lang === 'mermaid') parent.children[i] = draw(node);
        else if (node.children) walk(node);
      });
    };
    walk(tree);
  };
}
