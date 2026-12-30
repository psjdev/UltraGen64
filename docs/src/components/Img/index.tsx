import type {ComponentProps, ReactNode} from 'react';
import useBaseUrl from '@docusaurus/useBaseUrl';

/** A picture from static/. A plain <img> would miss it where the site lies in a folder, as on GitHub Pages. */
export default function Img({src, ...rest}: ComponentProps<'img'> & {src: string}): ReactNode {
  return <img {...rest} src={useBaseUrl(src)} />;
}
