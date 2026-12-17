# Talk – SpectralMangler and HyperVerb (EN v2)

*Bold headings are section markers, not to be read aloud. Every sentence is 15 words or fewer.*

---

## 1. Shortened text

**Opening**

Good morning, and thank you for being here. I'm Mattia Gabbriellini. Today I'll present two plugins for seventh-order Ambisonics: SpectralMangler and HyperVerb.

**The problem**

Ambisonics places sound sources in three-dimensional space. The higher the order, the sharper the localization. At seventh order, we work with 64 channels.
Yet in composition and live electronics, the workflow rarely changes. We process the sound in stereo, then decide where it goes. Space comes after sound. Live, this means parallel tracks, filter chains, encoders and complex routing.
This suite does the opposite: spatialization is part of the processing. I don't process a sound and then move it. I process it directly in space.

**The bin as an object**

To do this, we go below the scale of the whole sound. The short-time Fourier transform, or STFT, cuts the signal into windows. Each window holds about a thousand bins: narrow frequency bands. Each bin has its own amplitude and phase. A spectrogram is just these windows, side by side.
SpectralMangler treats each bin as an independent object. A bin can be frozen, moved, deleted, repeated, distorted, and placed in space.

**The events**

Who decides which bins change, and when? Chance, but controlled chance.
In each window, a Poisson distribution sets how many events start. Think of raindrops on a roof. The density sets the average, but each drop's timing is unpredictable.
Each event draws a frequency band, a duration and a fade time. The user sets a minimum and maximum for each value. The fade crossfades between original and processed sound. It prevents clicks and sets how much processing you hear.
These events drive five effects, chained in series.

**Glitch**

Glitch freezes a band of bins. When an event captures the band, it holds their amplitudes.
Freezing the phase too would produce a metallic buzz. A steady sound doesn't have a fixed phase: its phase rotates. So at capture, Glitch estimates each bin's instantaneous frequency, like a phase vocoder. From then on, the phase keeps rotating at that rate.
You hear a living snapshot of the spectrum. Then it fades back into the input.

**Blender**

Blender works on the frequency axis. Inside an event, each bin reads a nearby bin, chosen at random.
It's not a pitch shift: each bin moves independently. Some partials swap places, some duplicate, some vanish. The timbre turns grainy, but the spectral envelope stays roughly in place.

**Poisson**

Poisson is the simplest effect, and maybe the most striking. Inside each event, the bins are muted. Events fall like those raindrops, so holes open and close in the spectrum.
At low density, you hear small dropouts. At high density, the sound erodes into scattered fragments.

**Repeat**

Repeat has a memory: the last one and a half seconds of spectrum. When an event starts, a band of bins jumps back in time. It loops a fragment of that memory at its own speed.
Each band loops a different length at a different speed. The spectrum stutters in different places, at different rhythms.

**Transform**

Transform is less gentle than its siblings. It hits both amplitude and phase.
It can invert the energy, turning peaks into troughs. It can apply random gains or take the reciprocal. It can pixelate the spectrum by averaging blocks of bins: a spectral bitcrusher. And it can push the phase from robotic to whispered.

**Space**

Now the central point. Each processed bin gets its own random direction, within an azimuth and elevation range. It's then encoded in Ambisonics, up to seventh order.
Size makes the bin a sharp point or a broad patch. Diffusion spreads it into a cloud. Unprocessed bins stay where the original sound is.
So the sound isn't moved elsewhere: it shatters in space. Imagine a LEGO model hitting the floor. Some pieces break off and fly in different directions. The rest stays intact.
Here, the pieces are bins. They fly only within the region you choose. When the event ends, they snap back into place.

**Reverb4D**

Now HyperVerb, which combines two plugins: Reverb4D and Exploder.
Reverb4D is a feedback delay network reverb. Sixteen delay lines feed sound back into each other. Each line sits on a vertex of a four-dimensional polytope. The presets include a hypercube, a 24-cell and a Clifford torus.
Distances on the shape set the line lengths. Change the shape, and you change the room's colour, density and decay.

**The fourth dimension**

But what does a fourth dimension mean for listening?
Imagine a sphere passing through a plane. Someone living in the plane first sees nothing, then a point. The point grows into a circle, shrinks, and disappears.
Now go up one dimension. A four-dimensional shape passes through our three-dimensional space. In Reverb4D, the fourth dimension, W, is silence. Delay lines beyond a threshold on W are muted.
As the shape rotates, its vertices enter and leave our slice of space. Reverb tails vanish and reappear in different directions around the listener. The line lengths never change. The room breathes.

**Exploder**

Exploder starts from another question. Can a sound split into parts that behave differently in space?
The spectral split separates the input into four components: harmonics, transients, noise and formants. In a spectrogram, harmonics are horizontal lines, stable over time. Transients are vertical lines: short, and broad in frequency. What remains is noise. Formants are peaks in the spectral envelope: they give a voice its vowels.
The four parts always sum to the original sound. At unity levels, recombining them gives back the exact input. Changing the levels rebalances the source.
Each component then travels along a vector, from the centre toward a chosen direction. Near the centre, it's almost omnidirectional and enveloping. Farther out, it becomes increasingly focused. In effect, you explode a sound into its parts.
Without HOA, direct mode sends the four components to channels one to four. One component per loudspeaker.

**HyperVerb**

HyperVerb combines both ideas. The sixteen delay lines split into four groups, one per component. Each group is shifted in a different direction in 4D space. Harmonics go to the front, far from silence. Noise is pushed toward the silence axis.
As the shape rotates, each component gets its own reverb. That reverb fades out in one direction and returns from another.

**Latency**

One last technical point, important for live use. A 2048-sample STFT adds about 43 milliseconds of latency.
To cut it, I use asymmetric windows. The analysis window stays long, so frequency resolution doesn't change. But it drops off sharply at the end. The synthesis window is very short. Latency falls to about 5 milliseconds.
The component split uses a different trick. Each mask becomes a linear-phase filter that runs directly in the time domain. The masks sum to one, so reconstruction stays exact. Latency is again about 5 milliseconds.
The plugins run as VST3 and CLAP, on macOS, Windows and Linux.

**Closing**

Thank you for your attention. The QR code links to the project. My contact details are below.

---

## 2. Words and phrases you could remove

| Original | Why remove it | Use instead |
|---|---|---|
| *a **small** suite of plugins* | Undersells your own work in the first sentence. | *two plugins* |
| *designed for High Order Ambisonics **at the seventh order*** | Redundant: seventh order already implies HOA. | *for seventh-order Ambisonics* |
| *makes it possible to place* | Wordy; the verb is hidden inside "possible". | *places* |
| ***Today, however,** in composition…* | "Today" adds nothing; "however" is written style. | *Yet in composition…* |
| *only at the end **is its position decided*** | Passive inversion, hard to follow by ear. | *then decide where it goes* |
| ***The idea behind this suite is** the opposite* | Announces the idea instead of stating it. | *This suite does the opposite* |
| *an **integral** part of processing* | Filler adjective. | *part of the processing* |
| ***one must descend** to a scale smaller than…* | Impersonal and stilted when spoken. | *we go below the scale of…* |
| *approximately* (×4) | Formal; heavier to say aloud. | *about* |
| *each window into… bins: **one thousand small frequency bands*** | Repeats the number. | *narrow frequency bands* |
| *The spectrogram is **simply*** | Filler. | *is just* |
| ***starts from a simple principle:** treating each bin…* | Announces instead of stating. | *treats each bin as…* |
| *an object **in its own right*** | Longer than needed. | *independent object* |
| ***and finally** placed* | Filler. | *and placed* |
| ***determines how many events occur according to** a Poisson distribution* | Wordy. | *a Poisson distribution sets how many events start* |
| ***On average, as many occur as the density specifies*** | Convoluted structure. | *The density sets the average* |
| ***the possibility of controlling** how much…* | Nominalisation; verb buried in a noun. | *sets how much processing you hear* |
| ***however**, it would produce* | Written-style connector. | — (drop) |
| ***For this reason*** | Long connector. | *So* |
| ***at the moment of** capture* | Wordy. | *at capture* |
| ***The result is** a snapshot* | Announces instead of describing. | *You hear a living snapshot* |
| *others **are no longer read*** | Internal mechanism, not what the audience hears. | *some vanish* |
| *the drops **mentioned earlier*** | Unnecessary signposting. | *those raindrops* |
| ***one hears** / **as density is raised*** | Impersonal/passive. | *you hear / at high density* |
| ***And here is** the central point* | Filler opening. | *Now the central point.* |
| ***Two parameters determine how it appears:*** | Announces; the next sentence already names them. | — (drop) |
| *The effect is **therefore** not…* | Written-style connector. | *So the sound isn't…* |
| ***Let us move on to** HyperVerb, **which arises from the union of*** | Signposting + wordy. | *Now HyperVerb, which combines…* |
| ***What sets it apart is that*** | Filler. | — (drop) |
| ***Let us take** a sphere **and let it pass*** | Two "let"s; stilted. | *Imagine a sphere passing…* |
| *One can **literally** explode a sound* | Wrong word: the explosion is figurative, not literal. | *In effect, you explode…* |
| ***And if one is not working in** HOA* | Wordy, impersonal. | *Without HOA,* |
| ***One final technical note is important for live use.*** | Ungrammatical as spoken. | *One last technical point, important for live use.* |
| *asymmetric windows **have been used*** | Passive hides you, the author. | *I use asymmetric windows* |
| ***by contrast*** | Written-style connector. | *uses a different trick* |
| ***always** with approximately 5 ms* | Wrong meaning ("always" ≠ "still"). | *again about 5 ms* |

## 3. Generic words and specific replacements

| Generic word | Where | Specific replacement | Why |
|---|---|---|---|
| *precise* | localization | *sharper* / *narrower* | Says what improves: the image width. |
| *process / processing* | throughout | in effect sections: *freeze, scramble, mute, loop, distort* | Name the action whenever you can. |
| *deformed* | bin as object | *distorted* | More common in audio vocabulary. |
| *content* | Blender: "reads the content of another bin" | *amplitude and phase* (or just *reads a nearby bin*) | "Content" is vague. |
| *acts on* | Blender, Transform | *remaps* (Blender), *hits* (Transform) | Verbs that show the operation. |
| *energy remains roughly where it was* | Blender | *the spectral envelope stays roughly in place* | Names exactly what is preserved. |
| *effective* | Poisson "most effective" | *striking* / *musical* | Effective at what? Say the quality you mean. |
| *manipulate* | Transform phase | *zero, randomise, freeze or quantise* | Lists the real operations (use if time allows). |
| *spot* | Space: size | *patch* / *blob* | "Spot" suggests a point, the opposite of the meaning. |
| *diffuseness* | Space | *Diffusion* — or the exact label on your GUI | Use the name the audience will see in the plugin. |
| *figure* | Reverb4D | *shape* / *polytope* | In English "figure" also means a number or a diagram. |
| *character of the room* | Reverb4D | *colour, density and decay* | What actually changes with the shape. |
| *different points* | fourth dimension | *different directions around the listener* | Ties back to Ambisonics. |
| *zone* | HyperVerb | *direction* | Consistent with the spatial vocabulary. |
| *filter* | Latency | *linear-phase filter* (FIR) | An e-music audience knows the term; it explains why reconstruction is exact. |
| *the sound* (repeated) | throughout | *the input*, *the source*, *the signal* | Varies and clarifies which signal you mean. |
