---
name: building-a-page
description: How Frontend's builder makes a settled design in Vue so that it holds up with real data, by mouse and by keyboard, and what to try before handing it over. Read it before writing or changing any of the dashboard's pages.
---

# Building a page

A page can match its picture and still jump, lose somebody's place or say something false when the app stops answering. This page is about those. `building-a-job` has the rest of the job, and the commands are in the `AGENTS.md` of `C:\Orrery-Studio`.

Some of what follows is already in the dashboard's code, and the file is named. The rest comes from documentation and from a researcher's reasoning, and nobody here has run it. Those parts are marked **untried**. Try one before you build on it, and take the mark off, or the advice out, when you know.

## The list changes while they're reading

The page asks the app for news every ten seconds, and puts failed and late steps first, then those with the least time left. So a row can move at the moment somebody reaches for it.

The code already does this well in one place. In `pages/questions.js`, a question the director is in the middle of answering is held where it is, even when the app says it's closed.

Lists don't have that yet. **Untried:** while the pointer or the focus is in a list, let its rows change where they stand, and hold back new rows and new order until it leaves.

The browser won't do it for you. It keeps a reader's place when something is added above, but not when they're at the very top, and not when a row becomes absolutely positioned in the same change ([the specification](https://drafts.csswg.org/css-scroll-anchoring/)). Vue's own recipe for animating a list does exactly that to the rows that leave ([the guide](https://vuejs.org/guide/built-ins/transition-group.html)). **Untried:** we think the two together make the page jump. Scroll down a long list, take a row out above, and watch.

## Four ways to have nothing to show

Still loading, nothing there, failed, and old are different things to tell somebody. `steps/fetch.js` keeps them apart. Its `status` says whether the steps have come, and a list that's fetched later is `null` until it does, so the page never says "nothing" before it knows. When an ask fails, the last list stays. After three failures in a row the page says when it lost touch. Keep to that in anything new.

If you add something that's fetched for whichever row is picked, a slow answer for the last row can land on this one. Vue 3.5 has `onWatcherCleanup` to cancel the old request, and it has to be called before the first `await` ([the guide](https://vuejs.org/guide/essentials/watchers.html)). A request you cancelled yourself isn't a failure, so don't show it as one.

## Where the keyboard is

`components/Frame.vue` moves the focus to the title when a page opens. That's right for a new page. If picking a row ever changes the address, the same code would throw somebody to the top on every press, so check what it watches.

A button that's disabled while it works loses the focus. "Try again" uses `aria-disabled` for that reason. **Untried:** a row that has the focus may lose it when Vue moves the row, and will when the row goes. Press Tab to one, let the list change, and see where you are.

The words a screen reader is to hear go in an element that's there from the start, with only its text changing ([MDN](https://developer.mozilla.org/en-US/docs/Web/Accessibility/ARIA/Guides/Live_regions)). `Frame.vue` has one. Use it, and never mark the list itself, or every change in it is read out.

## Names longer than the picture's

A grid column of `1fr` won't go narrower than what's in it. Write `minmax(0, 1fr)`, and give a flex item `min-width: 0`. A name that's cut short has to be readable in full somewhere the keyboard can reach. Try a title of 200 characters and a long branch name, which has nowhere to break.

## This laptop, and that pane

The director reads the page in the app's own browser pane, about 706 wide. That pane refuses to let a page copy to the clipboard, which nobody knew until it was tried there. "Copy" now brings the words up to be copied by hand. Whatever you ask of the browser, ask it in the pane.

Judge type on this screen. `-webkit-font-smoothing`, which is in our styles, does nothing on Windows ([MDN](https://developer.mozilla.org/en-US/docs/Web/CSS/font-smooth)), so thin grey text looks as thin as it is.

The setting for reduced motion is on for the director, so that's the version to look at first. Windows also has a contrast mode that removes every shadow and gradient ([MDN](https://developer.mozilla.org/en-US/docs/Web/CSS/Reference/At-rules/@media/forced-colors)). Our cards are told apart by those. They have a transparent border too, which ought to show in that mode. **Untried.**

## Proving it

Arithmetic, order and wording go in plain files such as `steps/order.js`, where `npm test` reaches them without a browser. A component draws what they return. Never use `v-html` on anything the app sends, since a title can come from a pull request.

`tests/app.mjs` stands in for the app, and can be slow, stopped, or still loading when you tell it to. Go through the page with it at the four sizes: nothing in the list, one row, far too many, the long names, a failure, and a slow answer. Then put the mouse down and do the page's main errand by keyboard.

Time the page from opening to the work being on it. The chief engineer's line is half a second, and it took about 0.3 on 26 December. Over that, find out why before you hand it up.

A new library is the director's decision, however small. If you think one would help, tell your head.
