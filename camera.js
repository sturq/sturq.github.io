const space = document.querySelector('.space');
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
let x = 0, y = 0, nextX = 0, nextY = 0, frame = 0;

function queue() {
  if (!frame && !reduced.matches) frame = requestAnimationFrame(paint);
}
function paint() {
  frame = 0;
  if (reduced.matches) return;
  x += (nextX - x) * .17;
  y += (nextY - y) * .17;
  space.style.setProperty('--x', x.toFixed(3));
  space.style.setProperty('--y', y.toFixed(3));
  const travel = document.body.classList.contains('home')
    ? document.documentElement.scrollHeight - innerHeight
    : innerHeight * 1.5;
  const view = Math.min(1, Math.max(0, scrollY / Math.max(1, travel)));
  space.style.setProperty('--scroll', view.toFixed(4));
  space.style.setProperty('--sweep', Math.sin(Math.PI * view).toFixed(4));
  if (Math.abs(nextX - x) + Math.abs(nextY - y) > .003) queue();
}
addEventListener('pointermove', e => {
  if (e.pointerType === 'touch') return;
  nextX = 2 * e.clientX / innerWidth - 1;
  nextY = 2 * e.clientY / innerHeight - 1;
  queue();
}, {passive: true});
document.documentElement.addEventListener('pointerleave', () => { nextX = nextY = 0; queue(); });
addEventListener('scroll', queue, {passive: true});
addEventListener('resize', queue, {passive: true});
reduced.addEventListener('change', queue);
queue();
