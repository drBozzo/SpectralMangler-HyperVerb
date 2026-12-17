# Talk – SpectralMangler and HyperVerb (EN v3)

*Bold headings are section markers, not read aloud. Every sentence ≤ 15 words.*
*[AUDIO: file] = clip in Media/, played with key A on that slide (≈ 5 s each). Speech ≈ 900 words + 11 clips ≈ 8.5 min.*

---

**Opening – sound first**

[AUDIO: All 2.wav]

What you just heard was a single voice. Nothing was moved after processing. The processing itself was spatial.
Good morning, I'm Mattia Gabbriellini. Today: two plugins for seventh-order Ambisonics, SpectralMangler and HyperVerb.

**Over thirty years of spectral space**

Spreading a spectrum across loudspeakers is not new. Lippe and Settel did it in the nineties. Torchia and Lippe scattered 64 or more bands across multichannel arrays. Kim-Boyle drove spectral bands with flocking algorithms. Normandeau called it timbre spatialisation, splitting sounds into four to sixteen bands. In his words, "the spectrum exists as a whole only virtually, in the concert space."
Two problems remain. The first is control. A 2048-point frame has 1025 bins. Nobody can draw a thousand trajectories by hand.
The second is workflow. We still process in stereo, then decide where the sound goes. Live, that means parallel tracks, filter chains, encoders and complex routing.
My answer: chance controls the bins, and space is part of processing.

**SpectralMangler – controlled chance**

You all know the STFT; SpectralMangler treats each bin as an independent object. This is the source I'll use for every example. [AUDIO: Original.wav]
 Who decides which bins change, and when? A Poisson process, like raindrops on a roof. Density sets the average; each drop's timing stays unpredictable.
Each event draws a band, a duration and a fade, within user ranges. The fade crossfades dry and processed sound, so there are no clicks. Events drive five effects in series, grouped by what they change.

**Time – Glitch and Repeat**

Glitch freezes a band of bins: amplitudes hold, the spectrum stands still. Here's the counterintuitive part. To sound still, a frozen 1 kHz partial must keep spinning. Its phase turns more than ten times between two frames. Freeze the phase, and you get a metallic buzz. So Glitch estimates each bin's instantaneous frequency, and keeps the phase rotating. [AUDIO: Glitch 2.wav]
Repeat keeps the last second and a half of spectrum. Each event loops a band of that memory, at its own speed. The spectrum stutters in different places, at different rhythms. [AUDIO: Repeat 2.wav]

**Frequency, presence, shape – Blender, Poisson, Transform**

Frequency: Blender. Each bin reads a nearby bin, chosen at random. Partials swap, duplicate or vanish; the envelope stays roughly in place. [AUDIO: Blender 2.wav]
Presence: Poisson. Inside each event, bins are muted. Holes open and close like a cloud, until the sound erodes into fragments. [AUDIO: Poisson 2.wav]
Shape: Transform. It inverts peaks into troughs, pixelates the spectrum, and pushes phase toward robotic or whispered. [AUDIO: Transform 2.wav]

**Space**

Now the central point. Each processed bin gets its own direction, encoded up to seventh order. Size makes it a sharp point or a broad patch. Diffusion spreads it into a cloud. Unprocessed bins stay where the source is.
Imagine a LEGO model hitting the floor. Some pieces fly off in different directions; the rest stays intact. Here, the pieces are bins, flying only within the region you choose. When the event ends, they snap back into place.
At its lowest latency, that's about 384,000 bins per second, each free to fly.
 [AUDIO: All 2.wav – the opening clip again]

**Reverb4D**

HyperVerb combines two plugins: Reverb4D and Exploder.
In 1982, Stautner and Puckette assigned each delay line to a loudspeaker. Reverb4D assigns each line to a vertex of a four-dimensional shape. Sixteen lines, sixteen vertices: a hypercube, a 24-cell, a Clifford torus. Distances on the shape set the delays; change the shape, change the room.
The 24-cell is strange: it has no three-dimensional equivalent. So it's a room that cannot exist in our space.

**The fourth dimension**

But what does a fourth dimension mean for listening? Imagine a sphere passing through a plane. Someone in the plane sees a point, a growing circle, then nothing.
Now go up one dimension. In Reverb4D, the fourth axis, W, is silence. Lines beyond a threshold on W are muted. As the shape rotates, vertices enter and leave our slice of space. Tails vanish and return from other directions, while delay lengths never change. The room breathes. [AUDIO: 4d 2.wav]

**Exploder**

Exploder asks a different question. Can a sound split into parts that behave differently in space? It separates harmonics, transients, noise and formants, with median filtering and cepstral envelopes. The four parts always sum back to the exact input.
Each part travels along its own vector, from the centre outwards. Near the centre it's enveloping; farther out, it becomes a focused point. Without HOA, direct mode sends each part to its own loudspeaker. [AUDIO: Exploder 2.wav]

**HyperVerb**

HyperVerb joins both ideas. Each component feeds its own cell of four delay lines. You choose where each cell goes: azimuth, elevation, and W. W decides how close it sits to silence. So each component gets its own reverb, in its own region of space. Automate a direction, and that reverb moves on its own. Rotate the shape, and each reverb crosses the silence axis at its own moment. Tails vanish from one region and return in another. [AUDIO: Explode4d 2.wav]

**Latency**

One number matters for live use. The plugin listens to 43 milliseconds of sound, but answers in 5. Asymmetric windows keep the long analysis window, so resolution stays the same. Only the short synthesis window sets the latency. Everything runs as VST3 and CLAP, on macOS, Windows and Linux.

**What I need**

The four plugins work today, on three platforms. Now I need three things. Venues with HOA domes, to test them live. Composers, to use them in a piece. And testers on Windows, Linux and other DAWs.

**Closing**

For thirty years, spectral space needed a hand on every band. Here, chance takes care of the bins, and space is part of the sound. Thank you. If this talk gave you an idea for a new plugin, let's build it together. The QR code links to the project; my email is below.

---

## Notes (not to be read)

### What changed from v2, and why
1. **Sound first.** The talk opens with audio, not with a definition. The first sentence is about what the audience just heard.
2. **Positioning.** A 40-second lineage (Lippe & Settel → Torchia & Lippe → Kim-Boyle → Normandeau) shows you know the field. It sets up two *problems*, and the rest of the talk answers them: chance answers **control**, per-bin encoding answers **workflow**.
3. **Basics in one line.** Ambisonics and STFT are no longer explained; this audience knows them.
4. **Effects grouped** by what they change: time (Glitch, Repeat), frequency (Blender), presence (Poisson), shape (Transform). Time on Glitch goes to the phase paradox; Blender, Poisson and Transform are faster.
5. **Counterintuitive numbers**, all checked against the code:
   - Glitch: 1 kHz × 512 / 48 000 = 10.7 phase turns between frames.
   - Scale: 1025 bins × 375 frames/s (hop 128 at 48 kHz) ≈ 384 000 bins/s.
   - Latency: analysis window 2048 samples (43 ms), latency 256 samples (5.3 ms).
   - 24-cell: the only regular convex polytope with no 3D analogue.
   - Contrast: Normandeau's 4–16 bands vs. 1025 bins.
6. **Lineage for Reverb4D too**: Stautner & Puckette mapped delay lines to loudspeakers; you map them to 4D vertices.
7. **Closing echoes the opening problems**, so the talk has a frame.

### Audio examples (Media/, key A on the slide)
- Opening and Space: All 2.wav · STFT: Original.wav (dry, played once)
- Glitch 2 · Repeat 2 · Blender 2 · Poisson 2 · Transform 2 · 4d 2 (silence axis) · Exploder 2 · Explode4d 2 (HyperVerb)
- Test playback on the venue laptop and speakers: 24-bit WAV, stereo.

### References used for positioning
- Torchia, R. H. & Lippe, C. (2004). *Techniques for Multi-Channel Real-Time Spatial Distribution Using Frequency-Domain Processing.* NIME 2004, 116–119. doi:10.5281/zenodo.1176679
- Kim-Boyle, D. (2004). *Spectral Delays with Frequency Domain Processing.* DAFx-04, Naples.
- Kim-Boyle, D. (2006/2008). Spectral spatialisation with the Boids algorithm (cited in Torchia & Lippe's successors; check the exact ICMC reference before quoting the year).
- Normandeau, R. (2009). *Timbre Spatialisation: The medium is the space.* Organised Sound 14(3). Quote from his CIRMMT lecture abstract.
- Lippe, C. & Settel, Z. (1990s). Early FFT-based spectral processing and spatialisation in Max/MSP (Settel & Lippe 1994 is the usual citation).
- Stautner, J. & Puckette, M. (1982). *Designing Multi-Channel Reverberators.* Computer Music Journal 6(1).
- FitzGerald, D. (2010), Driedger, J. et al. (2014): median-filtering harmonic/percussive/residual separation.
