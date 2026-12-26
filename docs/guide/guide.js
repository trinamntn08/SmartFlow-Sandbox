// Shows the app windows from content.js with a button over each control.
// The address after # holds the whole state, so every explanation has its own link:
//   #build            a screen
//   #build/run        a topic on that screen
//   #tour/3           a step of the tour
(function () {
  'use strict';

  const { screens, overlays, topics, groups, tour } = window.GUIDE_CONTENT;
  const layout = window.GUIDE_LAYOUT;
  const firstScreen = 'build';
  const smallestSpot = 24; // in app pixels, so a port or a divider is easy to hit

  const byId = (id) => document.getElementById(id);
  const stageWindow = byId('window');
  const panel = byId('panel');
  const tip = make('span', { className: 'tip', hidden: true });
  let shownLayers = '';

  function make(tag, properties, ...children) {
    const element = Object.assign(document.createElement(tag), properties);
    element.append(...children);
    return element;
  }

  const hasTopic = (layer, topic) => layer.spots.some(([id]) => id === topic);

  // The menus from the toolbar down to the one named.
  function withParents(name) {
    const chain = [];
    for (let next = name; next; next = overlays[next].parent) chain.unshift(next);
    return chain;
  }

  // The menus and dialogs to show with a topic: the one it is in and the one it opens.
  function overlaysFor(screen, topic) {
    if (screen !== 'build' || !topic) return [];
    const opened = topics[topic].opens;
    const holder = Object.keys(overlays).find((name) => hasTopic(overlays[name], topic));
    return withParents(opened || holder);
  }

  function screenFor(topic, preferred) {
    if (hasTopic(screens[preferred], topic)) return preferred;
    if (overlaysFor('build', topic).length) return 'build';
    return Object.keys(screens).find((name) => hasTopic(screens[name], topic)) || firstScreen;
  }

  function readAddress() {
    const [place, item] = location.hash.slice(1).split('/');
    if (place === 'tour') {
      const step = Math.min(Math.max(parseInt(item, 10) || 1, 1), tour.length);
      return { screen: tour[step - 1].screen, step };
    }
    const screen = Object.hasOwn(screens, place) ? place : firstScreen;
    if (!item || !Object.hasOwn(topics, item)) return { screen };
    return { screen: screenFor(item, screen), topic: item };
  }

  const linkTo = (screen, topic) => `#${screenFor(topic, screen)}/${topic}`;

  // Places a box given in app pixels inside a parent of the given size.
  function place(element, [x, y, width, height], [parentWidth, parentHeight]) {
    element.style.left = `${(100 * x) / parentWidth}%`;
    element.style.top = `${(100 * y) / parentHeight}%`;
    element.style.width = `${(100 * width) / parentWidth}%`;
    element.style.height = `${(100 * height) / parentHeight}%`;
  }

  function grown([x, y, width, height]) {
    const extraWidth = Math.max(0, smallestSpot - width);
    const extraHeight = Math.max(0, smallestSpot - height);
    return [x - extraWidth / 2, y - extraHeight / 2, width + extraWidth, height + extraHeight];
  }

  function layerFor(name, description, alt, className) {
    const { size, areas } = layout[name];
    const picture = make('img', { src: `images/${name}.png`, alt, width: size[0], height: size[1] });
    const layer = make('div', { className: `layer ${className}` }, picture);
    for (const [topic, ...names] of description.spots)
      for (const area of names) {
        const box = grown(areas[area]);
        const spot = make('button', { type: 'button', className: 'spot' });
        spot.dataset.topic = topic;
        spot.dataset.area = area;
        spot.setAttribute('aria-label', topics[topic].title);
        spot.style.zIndex = Math.round(10000 / Math.sqrt(box[2] * box[3])); // small controls lie above their panel
        place(spot, box, size);
        layer.append(spot);
      }
    return layer;
  }

  function showLayers(screen, open) {
    const wanted = [screen, ...open].join(' ');
    if (wanted === shownLayers) return;
    shownLayers = wanted;
    const focused = stageWindow.contains(document.activeElement) ? document.activeElement.dataset : null;
    const main = layerFor(screen, screens[screen], screens[screen].alt, '');
    const layers = [main];
    for (const name of open) {
      if (overlays[name].dialog) layers.push(make('div', { className: 'shade' }));
      const overlay = layerFor(name, overlays[name], '', overlays[name].dialog ? 'dialog' : 'menu');
      place(overlay, [...layout[name].at, ...layout[name].size], layout[screen].size);
      layers.push(overlay);
    }
    layers.forEach((layer, order) => { layer.style.zIndex = order; });
    stageWindow.replaceChildren(...layers, tip);
    // The clicked button was replaced. Keep the keyboard position.
    if (focused)
      stageWindow.querySelector(`[data-topic="${focused.topic}"][data-area="${focused.area}"]`)
        ?.focus({ preventScroll: true });
  }

  function mark({ topic, step }) {
    const areas = step ? tour[step - 1].spots : null;
    for (const spot of stageWindow.querySelectorAll('.spot'))
      spot.setAttribute('aria-pressed', areas ? areas.includes(spot.dataset.area) : spot.dataset.topic === topic);
  }

  const heading = (text) => make('h3', { textContent: text });

  function topicLinks(screen, names) {
    return make('div', { className: 'links' },
      ...names.map((name) => make('a', { href: linkTo(screen, name), textContent: topics[name].title })));
  }

  function showTopic(screen, name) {
    const topic = topics[name];
    panel.replaceChildren(
      make('p', { className: 'kind', textContent: `${topic.group} · ${topic.kind}` }),
      make('h2', { textContent: topic.title }),
      make('p', { textContent: topic.text }));
    if (topic.do)
      panel.append(heading('Good to know'),
        make('ul', {}, ...topic.do.map((line) => make('li', { textContent: line }))));
    if (topic.keys)
      panel.append(heading('Keyboard'), make('dl', {}, ...topic.keys.flatMap(([keys, effect]) => [
        make('dt', {}, make('kbd', { textContent: keys })), make('dd', { textContent: effect })])));
    if (topic.see) panel.append(heading('See also'), topicLinks(screen, topic.see));
  }

  function showTourStep(step) {
    const { title, text } = tour[step - 1];
    const buttons = make('div', { className: 'steps-nav' });
    if (step < tour.length)
      buttons.append(make('a', { className: 'primary', href: `#tour/${step + 1}`, textContent: 'Next' }));
    else buttons.append(make('a', { className: 'primary', href: '#image', textContent: 'Explore this screen' }));
    if (step > 1) buttons.append(make('a', { href: `#tour/${step - 1}`, textContent: 'Back' }));
    if (step < tour.length) buttons.append(make('a', { href: `#${firstScreen}`, textContent: 'Leave the tour' }));
    panel.replaceChildren(
      make('p', { className: 'kind', textContent: `Your first run · ${step} of ${tour.length}` }),
      make('h2', { textContent: title }), make('p', { textContent: text }), buttons);
  }

  function showStart(screen) {
    const start = screens[screen].spots.map(([name]) => name)
      .filter((name) => topics[name].kind === 'Panel' || name === 'run' || name === 'mode');
    panel.replaceChildren(
      make('h2', { textContent: screens[screen].title }),
      make('p', { textContent: 'Click a part of the window, or start with one of these.' }),
      heading('Main parts'), topicLinks(screen, start));
  }

  function render() {
    const state = readAddress();
    const { screen, topic, step } = state;
    for (const link of byId('screens').children)
      if (link.hash === `#${screen}`) link.setAttribute('aria-current', 'true');
      else link.removeAttribute('aria-current');
    showLayers(screen, overlaysFor(screen, topic));
    mark(state);
    if (step) showTourStep(step);
    else if (topic) showTopic(screen, topic);
    else showStart(screen);
    panel.scrollTop = 0;
    tip.hidden = true;
    if (topic || step) bringIntoView();
  }

  function bringIntoView() {
    // A link can choose something outside the visible part of the picture.
    if (!stageWindow.contains(document.activeElement)) {
      const chosen = stageWindow.querySelector('[aria-pressed=true]') || stageWindow.querySelector('.layer:last-of-type');
      chosen.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    }
    // On a narrow page the explanation is below the picture. Show both.
    if (window.matchMedia('(max-width: 1000px)').matches) byId('stage').scrollIntoView({ block: 'start' });
  }

  function showTip(spot) {
    // The explanation already names the chosen control, and a label would cover the menu it opened.
    tip.hidden = spot.getAttribute('aria-pressed') === 'true';
    if (tip.hidden) return;
    tip.textContent = topics[spot.dataset.topic].title;
    const frame = stageWindow.getBoundingClientRect();
    const box = spot.getBoundingClientRect();
    const below = box.bottom - frame.top + 5;
    const top = below + tip.offsetHeight > frame.height ? box.top - frame.top + 5 : below;
    tip.style.left = `${Math.max(0, Math.min(box.left - frame.left, frame.width - tip.offsetWidth))}px`;
    tip.style.top = `${top}px`;
  }

  function buildIndex() {
    const list = byId('groups');
    for (const group of groups) {
      const items = Object.keys(topics).filter((name) => topics[name].group === group).map((name) => {
        const item = make('li', {}, make('a', { href: linkTo(firstScreen, name), textContent: topics[name].title }));
        const { title, text, do: notes = [] } = topics[name];
        item.dataset.words = [group, title, text, ...notes].join(' ').toLowerCase();
        return item;
      });
      list.append(make('section', { className: 'group' }, heading(group), make('ul', {}, ...items)));
    }
    byId('filter').addEventListener('input', (event) => {
      const wanted = event.target.value.trim().toLowerCase();
      let found = false;
      for (const group of list.children) {
        const items = [...group.querySelectorAll('li')];
        for (const item of items) item.hidden = !item.dataset.words.includes(wanted);
        group.hidden = items.every((item) => item.hidden);
        found = found || !group.hidden;
      }
      byId('no-match').hidden = found;
    });
  }

  function connectStage() {
    const spotOf = (event) => event.target.closest('.spot');
    const screenNow = () => readAddress().screen;
    stageWindow.addEventListener('click', (event) => {
      const spot = spotOf(event);
      if (spot) location.hash = `#${screenNow()}/${spot.dataset.topic}`;
    });
    stageWindow.addEventListener('contextmenu', (event) => {
      const menu = spotOf(event) && topics[spotOf(event).dataset.topic].context;
      if (!menu || screenNow() !== 'build') return;
      event.preventDefault();
      location.hash = `#build/${menu}`;
    });
    for (const type of ['pointerover', 'focusin'])
      stageWindow.addEventListener(type, (event) => {
        if (spotOf(event)) showTip(spotOf(event));
        else tip.hidden = true;
      });
    for (const type of ['pointerleave', 'focusout'])
      stageWindow.addEventListener(type, () => { tip.hidden = true; });
    document.addEventListener('keydown', (event) => {
      if (event.key === 'Escape' && event.target !== byId('filter')) location.hash = `#${screenNow()}`;
    });
    byId('reveal').addEventListener('change', (event) => {
      stageWindow.classList.toggle('revealed', event.target.checked);
    });
  }

  for (const [name, screen] of Object.entries(screens))
    byId('screens').append(make('a', { href: `#${name}`, textContent: screen.title }));
  buildIndex();
  connectStage();
  window.addEventListener('hashchange', render);
  render();
})();
