const toggle = document.querySelector('.nav-toggle');
const links = document.querySelector('.nav-links');

function closeNavigation(returnFocus = false) {
    if (!toggle || !links)
        return;
    const wasOpen = links.classList.contains('is-open');
    links.classList.remove('is-open');
    toggle.setAttribute('aria-expanded', 'false');
    if (returnFocus && wasOpen)
        toggle.focus();
}

if (toggle && links) {
    toggle.addEventListener('click', () => {
        const open = links.classList.toggle('is-open');
        toggle.setAttribute('aria-expanded', String(open));
    });
    links.addEventListener('click', (event) => {
        if (event.target.closest('a'))
            closeNavigation();
    });
    document.addEventListener('keydown', (event) => {
        if (event.key === 'Escape')
            closeNavigation(true);
    });
    window.addEventListener('resize', () => {
        if (window.innerWidth > 960)
            closeNavigation();
    });
}

for (const year of document.querySelectorAll('[data-year]'))
    year.textContent = String(new Date().getFullYear());

for (const carousel of document.querySelectorAll('[data-carousel]')) {
    const slides = [...carousel.querySelectorAll('[data-slide]')];
    const dots = [...carousel.querySelectorAll('[data-slide-to]')];
    const previous = carousel.querySelector('[data-prev]');
    const next = carousel.querySelector('[data-next]');
    const currentLabel = carousel.querySelector('[data-current]');
    let current = 0;

    function showSlide(index) {
        current = Math.max(0, Math.min(slides.length - 1, index));
        slides.forEach((slide, position) => {
            slide.hidden = position !== current;
        });
        dots.forEach((dot, position) => {
            const active = position === current;
            dot.classList.toggle('is-active', active);
            dot.setAttribute('aria-current', String(active));
        });
        previous.disabled = current === 0;
        next.disabled = current === slides.length - 1;
        currentLabel.textContent = String(current + 1);
    }

    previous.addEventListener('click', () => showSlide(current - 1));
    next.addEventListener('click', () => showSlide(current + 1));
    dots.forEach((dot) => {
        dot.addEventListener('click', () => showSlide(Number(dot.dataset.slideTo)));
    });
    carousel.addEventListener('keydown', (event) => {
        if (event.key === 'ArrowLeft') {
            event.preventDefault();
            showSlide(current - 1);
        } else if (event.key === 'ArrowRight') {
            event.preventDefault();
            showSlide(current + 1);
        }
    });
    showSlide(0);
}
