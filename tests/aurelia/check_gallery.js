// Exercise the offline page script with just the controls it uses.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const gallery = path.resolve(__dirname, "../../docs/terrace");
const html = fs.readFileSync(path.join(gallery, "index.html"), "utf8");

function control() {
    return {
        addEventListener(event, callback) { this[event] = callback; },
        setAttribute(name, value) { this[name] = value; },
        style: { setProperty(name, value) { this[name] = value; } },
    };
}

for (const [, file] of html.matchAll(/(?:src|href)="([^"]+)"/g)) {
    assert.ok(fs.statSync(path.join(gallery, file)).isFile(), file);
}
const elements = new Map([...html.matchAll(/ id="(\w+)"/g)].map(([, id]) => [id, control()]));
const buttons = [...html.matchAll(/<button /g)].map(control);
const slider = control();
assert.match(html, /<input type="range"/);
assert.equal(buttons.length, 4);
const document = {
    getElementById: id => elements.get(id),
    querySelectorAll: selector => selector === "nav button" ? buttons : [],
    querySelector: selector => selector === "input" ? slider : null,
};
const script = html.match(/<script>([\s\S]+?)<\/script>/)[1];
vm.runInNewContext(script, { document }, { filename: "docs/terrace/index.html" });

for (const index of [0, 3, 1, 2, 0]) {
    buttons[index].click();
    const timing = elements.get("timing").textContent;
    const intervals = [...timing.matchAll(/([\d.]+) ms \(([\d.]+) FPS\)/g)];
    assert.equal(intervals.length, 2);
    for (const [, ms, fps] of intervals) assert.equal(fps, (1000 / Number(ms)).toFixed(1));
    const active = buttons.filter(button => button["aria-pressed"] === "true");
    assert.deepEqual(active, [buttons[index]]);
    for (const [image, link] of [["before", "original"], ["after", "study"]]) {
        const file = image + "-" + index + ".png";
        assert.equal(elements.get(image).src, file);
        assert.equal(elements.get(link).href, file);
    }
}
for (const value of ["0", "43", "100"]) {
    slider.value = value;
    slider.input();
    assert.equal(elements.get("frame").style["--split"], value + "%");
}
console.log("Terrace gallery controls and local links passed");

function checkDuelGallery() {
    const dir = path.join(gallery, "../duel");
    const page = fs.readFileSync(path.join(dir, "index.html"), "utf8");
    const frames = [...page.matchAll(/<a href="([^"]+)" data-caption="([^"]+)">([^<]+)/g)]
        .map(([, href, caption, textContent]) => ({
            ...control(), href, dataset: { caption }, textContent,
            prepend(image) { assert.equal(image.src, href); },
        }));
    const ids = new Map([...page.matchAll(/ id="(\w+)"/g)].map(([, id]) => [id, control()]));
    const doc = {
        ...control(), getElementById: id => ids.get(id), createElement: control,
        querySelectorAll: selector => selector === "nav a" ? frames : [],
    };
    for (const [, file] of page.matchAll(/(?:src|href)="([^"]+)"/g)) {
        assert.ok(fs.statSync(path.join(dir, file)).isFile(), file);
    }
    assert.equal(new Set(frames.map(frame => frame.href)).size, 12);
    vm.runInNewContext(page.match(/<script>([\s\S]+?)<\/script>/)[1], { document: doc });
    for (const frame of frames) {
        frame.click({ preventDefault() {} });
        assert.equal(ids.get("frame").src, frame.href);
        assert.equal(ids.get("caption").textContent, frame.dataset.caption);
    }
    ids.get("next").onclick();
    assert.equal(ids.get("open").href, frames[0].href);
    doc.keydown({ key: "ArrowLeft" });
    assert.equal(ids.get("frame").src, frames.at(-1).href);
    const report = fs.readFileSync(path.join(dir, "duels.csv"), "utf8").trim().split("\n");
    assert.equal(report.length, 101);
    console.log("Combat gallery, keyboard controls, local links and report passed");
}
checkDuelGallery();

function checkCoastGallery(study) {
    const dir = path.join(gallery, "..", study);
    const page = fs.readFileSync(path.join(dir, "index.html"), "utf8");
    for (const [, file] of page.matchAll(/(?:src|href)="([^"]+)"/g)) {
        assert.ok(fs.statSync(path.join(dir, file)).isFile(), file);
    }
    const elements = Object.fromEntries([...page.matchAll(/ id="(\w+)"/g)]
        .map(([, id]) => [id, control()]));
    const doc = { getElementById: id => elements[id] };
    elements.range.value = page.match(/type="range"[^>]+value="(\d+)"/)[1];
    vm.runInNewContext(page.match(/<script>([\s\S]+?)<\/script>/)[1], { document: doc });
    const { frame, range, seam } = elements;
    assert.equal(frame.style["--split"], range.value + "%");
    for (const [mode, expected] of [["after", 0], ["before", 100], ["split", 50]]) {
        elements[mode].click();
        assert.equal(elements[mode]["aria-pressed"], "true");
        assert.equal(range.value, String(expected));
        assert.equal(seam.hidden, mode !== "split");
    }
    range.value = "73";
    range.input();
    assert.equal(frame.style["--split"], "73%");
    assert.equal(range["aria-valuetext"], "73% before, 27% after");
    if (study === "storm") {
        for (const checked of [true, false, true]) {
            elements.visor.checked = checked;
            elements.visor.change();
            assert.equal(elements.scene.src, checked ? "after.png" : "standard.png");
            assert.ok(fs.statSync(path.join(dir, elements.scene.src)).isFile());
        }
    }
    console.log(study, "comparison, endpoints and local links passed");
}
checkCoastGallery("coast");
checkCoastGallery("storm");

const radarDir = path.resolve(gallery, "../radar");
const radarPage = fs.readFileSync(path.join(radarDir, "index.html"), "utf8");
const radarFrames = [...radarPage.matchAll(/<a [^>]*href="([^"]+)"><img src="([^"]+)"/g)];
assert.equal(radarFrames.length, 4);
for (const [, target, file] of radarFrames) {
    assert.equal(target, file);
    assert.ok(fs.statSync(path.join(radarDir, file)).isFile(), file);
}
assert.deepEqual(fs.readFileSync(path.join(radarDir, "before.png")),
    fs.readFileSync(path.join(gallery, "../duel/flank.png")));
console.log("Radar comparison, original shot and gameplay links passed");
