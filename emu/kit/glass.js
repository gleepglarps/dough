/**
 * What the look of Prism needs beside glass.css, without any framework. Load it after lisse.js and icons.js, as plain scripts, so that a page also works
 * when it's opened with a double-click. It gives `Glass`:
 *
 *   Glass.icon('heart', 20)                     an element. In HTML: <i data-icon="heart" data-size="20"></i>
 *   Glass.menu(event or element, items)         items: { name, icon, keys, run, isOn, isDanger, isOff } or null for a line
 *   Glass.menuFor(element, () => items)         on a right click, and when it's held on a touchscreen, where it rises
 *   Glass.dialog({ title, content, buttons })   buttons: { name, isMain, run }; the last one is at the right. Gives back { close }
 *   Glass.ask({ title, text, buttons })         a small one with a question; a promise of the name that was chosen, or undefined
 *   Glass.notice({ title, text, icon, stays })  gives back what closes it
 *   Glass.segments(element, value => …)         for a .segments: tells what is chosen (each button has data-value)
 *   Glass.pane()                                opens or closes the left pane
 *   Glass.choose(element, value)                chooses in a .segments from outside
 */
window.Glass = (() => {
const calm = matchMedia('(prefers-reduced-motion: reduce)'), narrow = matchMedia('(width < 960px)'), root = document.documentElement
const make = (tag, look, ...inside) => { const e = document.createElement(tag); if (look) e.className = look; e.append(...inside); return e }

// ---- Icons
/** Lines as one path: ink is translucent, and would be darker where two of them cross. */
const circle = /<circle cx="([\d.]+)" cy="([\d.]+)" r="([\d.]+)"\/>/g
const asOne = svg => svg.replace(/<g fill="none"([^>]*)>([^]*?)<\/g>/g, (_, how, lines) => {
  const round = ' stroke-linejoin="round"', isRound = lines.includes(round) && !how.includes(round)   // (what has no such corners looks the same with it)
  return `<g fill="none"${how}${isRound ? round : ''}>${lines.replaceAll(round, '').replaceAll(circle, (_, x, y, r) => `<path d="M${x - r} ${y}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0Z"/>`).replaceAll(/(?<=<path d="[^"]*)"\/>\s*<path d="(?=M)/g, '')}</g>`
})


/** Bold up to 18 px, of lines from 20 px on and in menus. The control around it has the name. */
function icon(name, size = 18, lines = size >= 20) {
  const all = window.GlassIcons, svg = (lines ? all[`${name}-linear`] : undefined) ?? all[name] ?? all[`${name}-linear`]
  if (!svg) throw new Error(`There is no icon “${name}”. Add it with scripts/add_icons.py.`)
  const on = make('span', 'icon'); on.ariaHidden = 'true'; on.style.width = on.style.height = `${size}px`; on.innerHTML = asOne(svg)
  return on
}

// ---- Smooth corners
const smoothing = 0.65, outline = (width, height, radius) => Lisse.generatePath(width, height, { radius, smoothing })
/** An outline that fits any width, for what can't be measured: what lies ::after something. */
function fluid(radius, height) {
  const wide = 1000, high = height ?? 1000, words = outline(wide, high, radius).split(/[\s,]+/), steps = []
  const take = n => words.splice(0, n).map(Number), px = v => `${+v.toFixed(3)}px`, pair = (x, y) => `${px(x)} ${px(y)}`
  const from = (v, side) => v > side / 2 ? `calc(100% - ${px(side - v)})` : px(v), at = (x, y) => `${from(x, wide)} ${height === undefined ? from(y, high) : px(y)}`
  while (words.length) {
    const what = words.shift()
    if (what === 'M' || what === 'L') { const [x, y] = take(2); steps.push(`${what === 'M' ? 'from' : 'line to'} ${at(x, y)}`) }
    else if (what === 'c') { const [ax, ay, bx, by, x, y] = take(6); steps.push(`curve by ${pair(x, y)} with ${pair(ax, ay)} / ${pair(bx, by)}`) }
    else if (what === 'a') { const [r, , , , , x, y] = take(7); steps.push(`arc by ${pair(x, y)} of ${px(r)} cw`) }
    else if (what === 'Z') steps.push('close')
    else throw new Error(`"${what}" in an outline`)
  }
  return `shape(${steps.join(', ')})`
}

const sizes = new ResizeObserver(changes => {
  // (First all that is read, then all that is written.)
  const found = changes.flatMap(({ target: on, borderBoxSize: [{ inlineSize: width, blockSize: height }] }) => { if (!on.isConnected) sizes.unobserve(on); return on.isConnected && width && height ? [{ on, width, height, radius: parseFloat(getComputedStyle(on).borderTopLeftRadius) }] : [] })
  for (const { on, width, height, radius } of found) on.style.setProperty('--smooth', `path("${outline(width, height, radius)}")`)
})

// ---- One of a few
/** What is chosen lies on something raised, which slides to the next one. */
function raise(group) {
  let thumb = group.querySelector(':scope > .thumb'), last = group.dataset.last ?? ''
  const all = [...group.querySelectorAll(':scope > button')]
  if (!thumb) {
    thumb = make('span', 'thumb'); group.prepend(thumb); sizes.observe(thumb, { box: 'border-box' })
    for (const b of all) if (b.children.length === 0) { const text = b.textContent; b.replaceChildren(make('span', '', text)); b.firstChild.dataset.text = text }
    const watch = new ResizeObserver(() => place(false)); all.forEach(b => watch.observe(b))
  }
  function place(slides) {
    const on = all.find(b => b.ariaPressed === 'true'), to = on?.offsetWidth ? { opacity: '1', translate: `${on.offsetLeft}px ${on.offsetTop}px`, width: `${on.offsetWidth}px`, height: `${on.offsetHeight}px` } : { opacity: '0' }, now = Object.values(to).join()
    if (now === last) return
    Object.assign(thumb.style, to, { transition: slides && thumb.style.opacity === '1' ? '' : 'none' }); last = group.dataset.last = now
  }
  place(true)
}
function choose(group, value) { for (const b of group.querySelectorAll(':scope > button')) b.ariaPressed = String(b.dataset.value === String(value)); raise(group) }
function segments(group, tell) { group.addEventListener('click', e => { const b = e.target.closest('button'); if (!b || b.ariaPressed === 'true') return; choose(group, b.dataset.value); tell(b.dataset.value) }) }

// ---- What closes shrinks back to where it came from. What's in it is gone at once; a stand-in with its looks moves.
function goodbye(box) {
  const { left, top, width, height } = box.getBoundingClientRect(), scale = width / box.offsetWidth
  if (calm.matches || !width) return
  const last = make('div', `${box.className} going`), [x, y] = getComputedStyle(box).transformOrigin.split(' ').map(parseFloat)
  last.style.cssText = box.style.cssText
  Object.assign(last.style, { position: 'fixed', inset: 'auto', margin: '0', maxHeight: 'none', left: `${left - x * (1 - scale)}px`, top: `${top - y * (1 - scale)}px`, width: `${width / scale + 0.5}px`, height: `${height / scale}px`, transformOrigin: `${x}px ${y}px` })
  last.style.setProperty('--from', scale); last.setAttribute('open', ''); last.ariaHidden = 'true'; last.inert = true; last.popover = 'manual'
  const scrolled = [...box.querySelectorAll('.scroll')].map(e => e.scrollTop)
  last.append(...box.childNodes); document.body.append(last); last.showPopover()
  last.querySelectorAll('.scroll').forEach((e, i) => { e.scrollTop = scrolled[i] }); setTimeout(() => last.remove(), 280)
}

// ---- Menus and small panels. One at a time.
let open
function closePopup() { open?.close() }
/** `at`: an element, which it opens below (or above, if there's no room), or an event with a pointer for a right click. */
function popup(at, content, { lifted, isHeld } = {}) {
  const event = at instanceof Event ? at : undefined, from = event?.currentTarget ?? at, wasOpen = open?.from === from
  event?.preventDefault(); closePopup()
  if (wasOpen && event?.type !== 'contextmenu') return
  const box = make('div', 'popup glass', content), stop = new AbortController(), on = { capture: true, signal: stop.signal }, isMenu = content.matches('.menu'), inside = from.closest?.('dialog') ?? document.body, before = document.activeElement
  box.popover = 'manual'; inside.append(box)
  const r = lifted ? lifted.at : from.getBoundingClientRect(), isPointer = event?.type === 'contextmenu' && (event.clientX || event.clientY), isRight = !lifted && !isPointer && r.left + r.right > innerWidth
  if (isMenu && !lifted && !isPointer) box.style.minWidth = `${r.width}px`
  if (lifted) content.style.maxHeight = `${innerHeight - r.height - 38}px`
  box.showPopover()
  const w = box.offsetWidth, h = box.offsetHeight, wishX = isPointer ? event.clientX : isRight ? r.right - w : r.left, wishY = isPointer ? event.clientY : r.bottom + (lifted ? 10 : 6), last = innerHeight - h - 8
  const x = Math.max(8, Math.min(wishX, innerWidth - w - 8)), above = !lifted && !isPointer && wishY > last && r.top - 6 - h >= 8, y = above ? r.top - 6 - h : Math.max(8, Math.min(wishY, last))
  lifted?.by(Math.min(last - wishY, 0))
  Object.assign(box.style, { left: `${x}px`, top: `${y}px`, transformOrigin: `${isPointer ? event.clientX - x : lifted ? 24 : (r.left + r.right) / 2 - x}px ${above ? '100%' : '0'}` })
  if (from.ariaHasPopup) from.ariaExpanded = 'true'
  const close = () => { if (open?.box !== box) return; open = undefined; stop.abort(); if (from.ariaHasPopup) from.ariaExpanded = 'false'; const had = box.contains(document.activeElement); goodbye(box); box.remove(); lifted?.down(); if (had) before?.focus?.({ preventScroll: true }) }
  open = { box, from, close }
  if (isHeld) { box.style.pointerEvents = 'none'; for (const end of ['pointerup', 'pointercancel']) addEventListener(end, () => setTimeout(() => { box.style.pointerEvents = '' }, 60), { ...on, once: true }) }
  addEventListener('pointerdown', e => { if (!box.contains(e.target) && !from.contains?.(e.target)) close() }, on)
  addEventListener('keydown', e => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); close() } }, on)
  addEventListener('resize', () => { if (isMenu) close() }, on); addEventListener('scroll', e => { if (isMenu && !box.contains(e.target)) close() }, on)
  ;(box.querySelector('[aria-checked=true]') ?? box.querySelector('button:not(:disabled), input:enabled'))?.focus({ preventScroll: true })
  return { close }
}
/** In front of each name is its icon, or a checkmark if it's on. */
function listOf(items) {
  const list = make('div', 'menu'); list.role = 'menu'
  for (const i of items) {
    if (!i) { list.append(document.createElement('hr')); continue }
    const sign = make('span', 'sign'), b = make('button', i.isDanger ? 'danger' : '', sign, make('span', 'name', i.name)), canBeOn = 'isOn' in i
    b.type = 'button'; b.role = canBeOn ? 'menuitemradio' : 'menuitem'; b.disabled = Boolean(i.isOff)
    if (canBeOn) b.ariaChecked = String(Boolean(i.isOn))
    if (canBeOn ? i.isOn : i.icon) sign.append(icon(canBeOn ? 'check' : i.icon, 18, true))
    if (i.keys) b.append(make('kbd', '', i.keys))
    b.addEventListener('click', () => { closePopup(); i.run?.() }); b.addEventListener('pointermove', () => b.focus({ preventScroll: true }))
    list.append(b)
  }
  if (![...list.querySelectorAll('.sign')].some(s => s.firstChild)) list.querySelectorAll('.sign').forEach(s => s.remove())
  list.addEventListener('keydown', e => {
    const all = [...list.querySelectorAll('button:not(:disabled)')], at = all.indexOf(document.activeElement), found = e.key.length === 1 && e.key !== ' ' && !e.ctrlKey && !e.metaKey ? all.findIndex((_, i) => all[(at + 1 + i) % all.length].textContent.toLowerCase().startsWith(e.key.toLowerCase())) : -1
    const to = { ArrowDown: at + 1, ArrowUp: at < 0 ? -1 : at - 1, Home: 0, End: -1 }[e.key] ?? (found >= 0 ? at + 1 + found : undefined)
    if (to !== undefined) { e.preventDefault(); all.at((to + all.length) % all.length)?.focus() }
  })
  return list
}
const menu = (at, items) => popup(at, listOf(items))

/** What is held rises: a stand-in lies over a dimmed window, while the element itself waits, unseen. */
function lift(on) {
  on.classList.remove('pressed'); on.getAnimations().forEach(a => a.finish())
  const at = on.getBoundingClientRect(), shade = make('div', 'shade'), copy = make('div', 'copy', on.cloneNode(true)), layer = make('div', 'lift', shade, copy)
  Object.assign(copy.style, { left: `${at.left}px`, top: `${at.top}px`, width: `${at.width}px`, height: `${at.height}px` })
  copy.style.setProperty('--rise', Math.min(1.05, 1 + 14 / at.width))   // (what's wide stays in the window)
  layer.ariaHidden = 'true'; layer.inert = true; layer.popover = 'manual'; document.body.append(layer); layer.showPopover(); Object.assign(on.style, { opacity: '0', transition: 'none' })
  const show = () => { on.style.opacity = ''; void getComputedStyle(on).opacity; on.style.transition = '' }
  return {
    at, by: y => { copy.style.translate = `0 ${y}px` },
    down() {
      layer.classList.add('leaves'); setTimeout(() => { show(); layer.remove() }, 300)
      requestAnimationFrame(() => { const now = on.getBoundingClientRect(); if (on.isConnected && Math.abs(now.top - at.top) < 1) copy.style.translate = '0 0'; else { show(); copy.classList.add('gone') } })
    },
  }
}
function menuFor(on, items) {
  let touched = false
  on.addEventListener('contextmenu', e => { if (touched) e.preventDefault(); else menu(e, items()) })
  on.addEventListener('pointerdown', e => {
    touched = e.pointerType === 'touch'
    if (!touched || !e.isPrimary) return
    let isUp = false
    const stop = new AbortController(), way = { signal: stop.signal, capture: true }
    const waits = [setTimeout(() => on.classList.add('pressed'), 130), setTimeout(() => { isUp = true; popup(on, listOf(items()), { lifted: lift(on), isHeld: true }) }, 400)]
    const end = () => { waits.forEach(clearTimeout); on.classList.remove('pressed'); stop.abort(); if (isUp) { const c = new AbortController(); addEventListener('click', x => { x.preventDefault(); x.stopPropagation() }, { capture: true, signal: c.signal }); setTimeout(() => c.abort(), 50) } }
    addEventListener('pointermove', m => { if (!isUp && Math.hypot(m.clientX - e.clientX, m.clientY - e.clientY) > 8) end() }, way)
    addEventListener('pointerup', end, way); addEventListener('pointercancel', end, way)
  })
  on.addEventListener('touchmove', e => { if (open?.from === on) e.preventDefault() }, { passive: false })
  on.style.webkitTouchCallout = 'none'
}

// ---- Dialogs
function dialog({ title, content, buttons = [{ name: 'Done', isMain: true }], isAlert = false, canLeave = true, closed }) {
  closePopup()
  const box = make('dialog', `dialog glass${isAlert ? ' alert' : ''}`), name = make('h2', '', title), foot = make('div', 'buttons'), body = make('div', 'scroll')
  name.id = `title-${Math.random().toString(36).slice(2)}`; box.setAttribute('aria-labelledby', name.id); if (isAlert) box.role = 'alertdialog'
  body.append(content); box.append(make('header', '', name), body, foot)
  let isOpen = true
  const close = chosen => { if (!isOpen) return; isOpen = false; closePopup(); goodbye(box); box.close(); box.remove(); closed?.(chosen) }
  for (const b of buttons) { const on = make('button', `pill ${b.isMain ? 'main' : 'plain'}`, b.name); on.type = 'button'; on.addEventListener('click', async () => { if (await b.run?.() !== false) close(b.name) }); foot.append(on) }
  box.addEventListener('cancel', e => { e.preventDefault(); if (canLeave) close() })
  box.addEventListener('pointerdown', e => { if (e.target !== box || isAlert || !canLeave) return; const r = box.getBoundingClientRect(); if (e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom) close() })
  document.body.append(box); box.showModal()
  return { box, close }
}
const ask = ({ title, text, buttons }) => new Promise(done => dialog({ title, content: make('p', 'muted', text), buttons, isAlert: true, closed: done }))

function notice({ title, text = '', icon: sign = 'info-circle', stays = false }) {
  const place = document.querySelector('.notices') ?? (() => { const p = make('div', 'notices'); p.ariaLive = 'polite'; (document.querySelector('.window') ?? document.body).append(p); return p })()
  const words = make('span', '', make('strong', '', title), text), on = make('div', 'notice glass', icon(sign), words), close = () => { on.classList.add('gone'); setTimeout(() => on.remove(), 250) }
  place.append(on); on.addEventListener('click', close); if (!stays) setTimeout(close, 3500)
  return close
}

// ---- The left pane: beside the stage, or a drawer over it in a small window
const pane = (isOpen = document.querySelector('.window').dataset.left !== 'open') => {
  const on = document.querySelector('.window'), left = on.querySelector(':scope > .pane.left')
  on.dataset.left = isOpen ? 'open' : 'closed'; left.inert = !isOpen
  for (const b of document.querySelectorAll('[data-pane]')) b.ariaPressed = String(isOpen)
}

// ---- What is on the page, now and later
function find(on) {
  if (!(on instanceof HTMLElement)) return
  for (const e of [on, ...on.querySelectorAll('*')]) {
    if (!(e instanceof HTMLElement)) continue
    if (e.dataset.icon) { e.replaceWith(icon(e.dataset.icon, Number(e.dataset.size ?? 18), e.dataset.lines !== undefined || undefined)); continue }
    if (parseFloat(getComputedStyle(e).borderTopLeftRadius) > 0) sizes.observe(e, { box: 'border-box' })
    if (e.matches('.segments')) raise(e)
    if (e.matches('input[type=range]')) share(e)
  }
}
const share = e => e.style.setProperty('--at', (e.value - e.min) / ((e.max || 100) - e.min))
function start() {
  root.style.setProperty('--smooth-knob', fluid(8, 16))
  find(document.body)
  new MutationObserver(all => { for (const { addedNodes } of all) addedNodes.forEach(find) }).observe(document.body, { childList: true, subtree: true })
  addEventListener('pointerdown', () => { root.dataset.by = 'pointer' }, true); addEventListener('keydown', () => { root.dataset.by = 'keyboard' }, true)
  addEventListener('input', e => { if (e.target.matches?.('input[type=range]')) share(e.target) }, true)
  const on = document.querySelector('.window'), stage = on?.querySelector(':scope > .stage')
  if (on?.querySelector(':scope > .pane.left')) {
    const dim = make('div', 'dim'); on.append(dim); dim.addEventListener('click', () => pane(false))
    pane(!narrow.matches); narrow.addEventListener('change', () => pane(!narrow.matches))
    addEventListener('keydown', e => { if (e.key === 'Escape' && !e.defaultPrevented && narrow.matches && on.dataset.left === 'open') pane(false) })
    for (const b of document.querySelectorAll('[data-pane]')) b.addEventListener('click', () => pane())
  }
  if (stage) { const edge = make('div', 'edge', make('i'), make('i'), make('i')); stage.after(edge); stage.addEventListener('scroll', () => on.toggleAttribute('data-under', stage.scrollTop > 4), { passive: true }) }
}
if (document.readyState === 'loading') addEventListener('DOMContentLoaded', start); else start()

return { icon, menu, menuFor, popup, closePopup, dialog, ask, notice, segments, choose, pane, make }
})()
