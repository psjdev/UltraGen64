import React, {useRef, type ReactNode} from 'react';
import styles from './styles.module.css';

type Props = {title: string; wide: string; narrow: string};

// The SVG comes from src/plugins/diagrams.mjs, made from the page's own text at build time.
export default function Diagram({title, wide, narrow}: Props): ReactNode {
  const dialog = useRef<HTMLDialogElement>(null);
  return (
    <figure className={styles.figure}>
      <div className={styles.wide} dangerouslySetInnerHTML={{__html: wide}} />
      <div
        className={styles.narrow}
        tabIndex={0}
        role="group"
        aria-label={title}
        dangerouslySetInnerHTML={{__html: narrow}}
      />
      <figcaption className={styles.caption}>
        <span>{title}</span>
        <button type="button" className={styles.enlarge} onClick={() => dialog.current?.showModal()}>
          Enlarge
        </button>
      </figcaption>
      <dialog
        ref={dialog}
        className={styles.dialog}
        aria-label={title}
        onClick={(event) => event.target === dialog.current && dialog.current?.close()}>
        <form method="dialog" className={styles.bar}>
          <strong>{title}</strong>
          <button type="submit" className={styles.enlarge}>
            Close
          </button>
        </form>
        <div className={styles.large} dangerouslySetInnerHTML={{__html: wide}} />
      </dialog>
    </figure>
  );
}
