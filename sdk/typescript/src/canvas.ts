import type { Position, Viewport } from './workspace.js';
import { workspaceDefaults as defaults } from './workspace-defaults.js';

export const canvasMetrics = Object.freeze({
  cardWidth: defaults.cardWidth, headerHeight: defaults.headerHeight,
  portRowHeight: defaults.portRowHeight, footerHeight: defaults.footerHeight,
  rowStep: defaults.rowStep, cardGap: defaults.cardGap, rowClearance: defaults.rowClearance,
  fitPadding: defaults.fitPadding, fitMaxZoom: defaults.fitMaxZoom, wheelZoom: defaults.wheelZoom,
  buttonZoom: defaults.buttonZoom, minZoom: defaults.minZoom, maxZoom: defaults.maxZoom,
});

export function cardHeight(portRows: number) {
  return defaults.headerHeight + defaults.portRowHeight * Math.max(1, portRows) + defaults.footerHeight;
}

export function portOffset(row: number, output: boolean): Position {
  return { x: output ? defaults.cardWidth : 0, y: defaults.headerHeight + defaults.portRowHeight * (row + .5) };
}

type Card = Position & { readonly height: number };
type Size = { readonly width: number; readonly height: number };

/** Start below the selected card. Each collision skips to the first grid row clear of that card. */
export function freeSpot(cards: readonly Card[], origin: Position, height: number): Position {
  const x = origin.x;
  let y = origin.y + defaults.rowStep;
  const clearance = (h: number) => Math.max(defaults.rowClearance, h + defaults.cardGap);
  const column = cards.filter(card => Math.abs(card.x - x) < defaults.cardWidth + defaults.cardGap);
  for (const other of column.sort((a, b) => a.y - b.y)) {
    if (other.y - y >= clearance(height)) break;
    const overlap = other.y + clearance(other.height) - y;
    if (overlap > 0) y += Math.ceil(overlap / defaults.rowStep) * defaults.rowStep;
  }
  return { x, y };
}

export function zoomViewport(view: Viewport, center: Position, factor: number): Viewport {
  const scale = Math.min(defaults.maxZoom, Math.max(defaults.minZoom, view.scale * factor));
  const ratio = scale / view.scale;
  return { ...view, x: center.x - (center.x - view.x) * ratio, y: center.y - (center.y - view.y) * ratio, scale };
}

export function fitViewport(bounds: Position & Size, surface: Size): Viewport {
  const scale = Math.max(defaults.minZoom, Math.min(defaults.fitMaxZoom,
    (surface.width - defaults.fitPadding) / bounds.width, (surface.height - defaults.fitPadding) / bounds.height));
  return {
    x: (surface.width - bounds.width * scale) / 2 - bounds.x * scale,
    y: (surface.height - bounds.height * scale) / 2 - bounds.y * scale, scale,
  };
}
