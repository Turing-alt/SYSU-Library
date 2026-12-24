    function startParticleGuide(THREE) {
      const reduced = matchMedia('(prefers-reduced-motion: reduce)');
      const entering = root.classList.contains('library-entry');
      const libraryEntryTiming = { particle: 1100, uiDelay: 260 };
      const renderer = new THREE.WebGLRenderer({ antialias: false, alpha: true, powerPreference: 'high-performance' });
      renderer.setClearColor(0x000000, 0);
      renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 1.65));
      visual.prepend(renderer.domElement);

      const scene = new THREE.Scene();
      const camera = new THREE.OrthographicCamera(-7, 7, 5, -5, .1, 100);
      camera.position.set(0, 3.8, 16);
      camera.lookAt(0, 0, 0);
      const guide = new THREE.Group();
      scene.add(guide);

      // Repeatable particle layout: each point has a fixed geometric home, phase and shade.
      let seed = 32687;
      const random = () => ((seed = (1664525 * seed + 1013904223) >>> 0) / 4294967296);
      const points = [];
      const add = (x, y, z, shade, alpha, drift) => {
        points.push(x, y, z, shade, alpha, drift, random() * 6.28318);
      };
      const TAU = Math.PI * 2;
      const variation = amount => (random() - .5) * amount;

      // Full, featureless sphere. Front and back particles produce volume without a side-lit face.
      for (let i = 0; i < 43000; i++) {
        const v = random() * 2 - 1;
        const a = random() * TAU;
        const r = 1.58 + variation(.035);
        const s = Math.sqrt(1 - v * v);
        const x = r * s * Math.cos(a);
        const z = r * s * Math.sin(a);
        const front = .72 + .28 * Math.max(0, z / r);
        add(x, 2.18 + r * v, z, (.64 + random() * .34) * front, .28 + random() * .48, .020);
      }
      // A sparse inner volume softens the sphere's silhouette and avoids a hollow wire shell.
      for (let i = 0; i < 7000; i++) {
        const v = random() * 2 - 1, a = random() * TAU;
        const r = 1.56 * Math.cbrt(random()) * .95;
        const s = Math.sqrt(1 - v * v);
        add(r * s * Math.cos(a), 2.18 + r * v, r * s * Math.sin(a), .42 + random() * .28, .16 + random() * .22, .025);
      }

      // Upper half of a 3D ellipsoid. Its pole sits inside the head; the counter hides its equator.
      const bodyBaseY = -1.58;
      const bodyRadiusX = 2.24;
      const bodyRadiusY = 2.52;
      const bodyRadiusZ = 1.21;
      for (let i = 0; i < 31500; i++) {
        // Uniform height sampling avoids a particle pile-up at the upper pole.
        const height = random();
        const ring = Math.sqrt(1 - height * height);
        const a = random() * TAU;
        const x = bodyRadiusX * ring * Math.cos(a) + variation(.018);
        const y = bodyBaseY + bodyRadiusY * height + variation(.018);
        const z = bodyRadiusZ * ring * Math.sin(a) + variation(.018);
        // The head hides the center of the overlapping dome; keep the shoulder arc visible.
        let visibility = 1;
        if (y > .60) {
          const headOutline = Math.sqrt(Math.max(0, 1.58 ** 2 - (y - 2.18) ** 2));
          const edge = Math.max(0, Math.min(1, (Math.abs(x) - headOutline + .04) / .18));
          visibility = edge * edge * (3 - 2 * edge);
        }
        add(x, y, z, .53 + random() * .38, (.25 + random() * .38) * visibility, .025);
      }

      // Counter top: an elliptical perspective rim and a quiet, dark surface.
      const counterY = -1.58;
      const counterRadiusX = 4.46;
      for (let i = 0; i < 18000; i++) {
        const a = random() * TAU;
        const depth = random();
        const radial = random() < .65 ? .975 + variation(.035) : Math.sqrt(random()) * .96;
        const x = counterRadiusX * radial * Math.cos(a);
        const z = 1.13 * radial * Math.sin(a);
        const edge = radial > .94;
        const shade = edge ? .70 + random() * .3 : .20 + random() * .26;
        const alpha = edge ? .37 + random() * .44 : .10 + depth * .17;
        add(x, counterY + variation(.018), z, shade, alpha, .013);
      }
      // The front half of the cylinder is a deep, dark particulate plane.
      for (let i = 0; i < 61000; i++) {
        const a = random() * Math.PI;
        const t = random();
        const y = counterY - t * 2.75;
        const front = Math.sin(a);
        const fade = 1 - .55 * t;
        add(counterRadiusX * Math.cos(a) + variation(.025), y,
          1.13 * front + variation(.025),
          (.40 + random() * .46) * fade,
          (.22 + random() * .34) * fade,
          .018);
      }
      // Loose edge grains make the assembled form feel porous, not solid.
      for (let i = 0; i < 17000; i++) {
        const a = random() * TAU;
        const r = 1.65 + random() * .55;
        const y = 2.18 + (random() * 2 - 1) * 1.87;
        if (random() < .58) add(r * Math.cos(a), y, r * Math.sin(a), .21 + random() * .21, .09 + random() * .16, .05);
        else add((random() * 2 - 1) * 5.1, -4.05 + random() * .66,
          (random() * 2 - 1) * 1.45, .22 + random() * .20, .09 + random() * .13, .048);
      }

      const count = points.length / 7;
      const position = new Float32Array(count * 3);
      const attrs = new Float32Array(count * 4);
      const idleTargets = new Float32Array(count * 4);
      const resultTargets = new Float32Array(count * 4);
      const strandIds = new Float32Array(count).fill(-1);
      const fieldExitRates = new Float32Array(count).fill(1);
      // Only the result stream uses this perspective camera; the guide and search field keep their existing camera.
      const resultFlowConfig = {
        cameraDistance: 17, startDepth: -22, startOffsetX: .9, startOpacity: .08,
        approachPower: 1.7, fieldExitPower: .65, fieldFade: [.22, .95],
        strandDelay: [0, .025, .045, .055], strandStartDepth: [-.25, .35, -.15, .45],
        strandDensity: [1, .38, .76, .72], overscan: 1.48,
        // One non-periodic spine. Coordinates use a normalized vertical domain; resize supplies its extent.
        spine: [
          [-4.75,-1,.08],[-4.70,-.74,-.04],[-4.50,-.48,.12],[-4.66,-.19,.03],
          [-4.42,.08,-.10],[-4.57,.36,.09],[-4.32,.65,.04],[-4.39,1,-.06]
        ],
        widths: [.70,.84,1.02,.76,.89,1.09,.81,.73]
      };
      const flowSpine = new THREE.CatmullRomCurve3(
        resultFlowConfig.spine.map(p => new THREE.Vector3(...p)), false, 'centripetal');
      const flowCenter = t => flowSpine.getPoint(Math.max(0, Math.min(1, t)));
      const flowWidth = t => {
        const at = Math.max(0, Math.min(resultFlowConfig.widths.length - 1.00001,
          t * (resultFlowConfig.widths.length - 1)));
        const i = Math.floor(at), blend = at - i;
        const eased = blend * blend * (3 - 2 * blend);
        return resultFlowConfig.widths[i] * (1 - eased) + resultFlowConfig.widths[i + 1] * eased;
      };
      const branchOffset = (strand, t) => strand === 2
        ? -.19 - .31 * Math.exp(-Math.pow((t - .29) / .18, 2))
        : strand === 3 ? .18 + .33 * Math.exp(-Math.pow((t - .71) / .19, 2)) : 0;
      // Stable Gaussian cross-sections create a traceable core and naturally thinning edges.
      const gaussian = () => Math.sqrt(-2 * Math.log(Math.max(random(), 1e-7))) * Math.cos(TAU * random());
      const resultCamera = new THREE.PerspectiveCamera(35, 1, .1, 100);
      resultCamera.position.set(0, 0, resultFlowConfig.cameraDistance);
      resultCamera.lookAt(0, 0, 0);
      const resultProjectionView = new THREE.Matrix4();
      // Search field only: grouped, incomplete traces rather than a full-height curtain.
      const searchFieldConfig = {
        seed: 715031, streamCount: 54, centerClearWidth: 5.6,
        minStreamLength: 1.4, maxStreamLength: 8.25,
        clusters: [
          { center: -7.45, width: .75, count: 7 }, { center: -5.2, width: .88, count: 12 },
          { center: -3.35, width: .58, count: 6 }, { center: 3.35, width: .55, count: 5 },
          { center: 5.5, width: .82, count: 11 }, { center: 7.5, width: .7, count: 8 }
        ],
        isolated: [-6.4, -2.9, 2.9, 4.45, 6.5]
      };
      let fieldSeed = searchFieldConfig.seed;
      const fieldRandom = () => ((fieldSeed = (1664525 * fieldSeed + 1013904223) >>> 0) / 4294967296);
      const fieldVariation = amount => (fieldRandom() - .5) * amount;
      const streamXs = searchFieldConfig.clusters.flatMap(cluster =>
        Array.from({ length: cluster.count }, () => cluster.center + fieldVariation(cluster.width))
      ).concat(searchFieldConfig.isolated.map(x => x + fieldVariation(.12)));
      const columns = streamXs.slice(0, searchFieldConfig.streamCount).map(x => {
        const rank = fieldRandom();
        const tier = rank < .20 ? 2 : rank < .58 ? 1 : 0;
        const lengthRank = fieldRandom();
        const spanY = lengthRank < .16 ? 7.2 + fieldRandom() * (searchFieldConfig.maxStreamLength - 7.2)
          : lengthRank < .51 ? 3.8 + fieldRandom() * 2.1
          : searchFieldConfig.minStreamLength + fieldRandom() * 2.0;
        const centerY = fieldVariation(spanY > 7 ? 2.8 : 7.2);
        const gapCount = tier === 2 ? 1 : tier === 1 ? 1 + (fieldRandom() < .35 ? 1 : 0) : 1 + (fieldRandom() < .65 ? 1 : 0);
        const gaps = Array.from({ length: gapCount }, () => ({
          y: centerY + fieldVariation(spanY * .68),
          width: .18 + fieldRandom() * (tier === 2 ? .32 : .72)
        }));
        return {
          x: Math.sign(x) * Math.max(Math.abs(x), searchFieldConfig.centerClearWidth / 2),
          z: fieldVariation(2.2), tier, centerY, spanY, gaps,
          density: tier === 2 ? .82 + fieldRandom() * .17 : tier === 1 ? .48 + fieldRandom() * .24 : .16 + fieldRandom() * .22,
          shift: Math.sign(x) * (5.8 + fieldRandom() * 2.1)
        };
      });
      const fieldHash = value => {
        const n = Math.sin(value * 127.1 + 78.233) * 43758.5453;
        return n - Math.floor(n);
      };
      columns.forEach((column, index) => {
        column.lean = (fieldHash(index * 3 + 1) - .5) * .07;
        column.bend = (fieldHash(index * 3 + 2) - .5) * .12;
        column.exitRate = .88 + fieldHash(index * 11 + 7) * .24;
        column.exitDepth = -.35 - fieldHash(index * 13 + 8) * .7;
        if (column.spanY > 7.5 && index % 3 === 0) {
          column.gaps.push({
            y: column.centerY + (fieldHash(index * 5 + 3) - .5) * column.spanY * .52,
            width: .16 + fieldHash(index * 7 + 4) * .26
          });
        }
      });
      for (let i = 0; i < count; i++) {
        const p = i * 7, q = i * 3, a = i * 4;
        position[q] = points[p]; position[q + 1] = points[p + 1]; position[q + 2] = points[p + 2];
        attrs[a] = points[p + 3]; attrs[a + 1] = points[p + 4]; attrs[a + 2] = points[p + 5]; attrs[a + 3] = points[p + 6];
        if (i % 5 === 0) {
          const rank = random();
          const strand = rank < .65 ? 0 : rank < .75 ? 1 : rank < .875 ? 2 : 3;
          strandIds[i] = strand;
          const t = random();
          const v = flowCenter(t);
          const width = flowWidth(t);
          const sigmaX = strand === 0 ? .34 : strand === 1 ? .64 : .19;
          const sigmaZ = strand === 0 ? .30 : strand === 1 ? .66 : .20;
          const cross = Math.max(-2, Math.min(2, gaussian())) * width * sigmaX;
          const x = v.x + branchOffset(strand, t) + cross;
          const y = v.y;
          const z = v.z + Math.max(-2.15, Math.min(2.15, gaussian())) * sigmaZ;
          idleTargets[a] = -1.7 + (x + 4.9) * .37;
          idleTargets[a + 1] = y * 2.2;
          idleTargets[a + 2] = z - 7.5;
          idleTargets[a + 3] = 0;
          resultTargets[a] = x;
          resultTargets[a + 1] = y;
          resultTargets[a + 2] = z;
          resultTargets[a + 3] = (random() < .055 ? 3.25 : 1.45 + random() * 1.15)
            * resultFlowConfig.strandDensity[strand];
        } else {
          const column = columns[(i * 37) % columns.length];
          fieldExitRates[i] = column.exitRate;
          const y = -5.2 + fieldRandom() * 10.4;
          const relativeY = (y - column.centerY) / column.spanY;
          idleTargets[a] = column.x + column.lean * relativeY
            + column.bend * (relativeY * relativeY - .12) + fieldVariation(.085);
          idleTargets[a + 1] = y;
          idleTargets[a + 2] = column.z + fieldVariation(.17);
          const edge = Math.max(0, Math.min(1, (column.spanY / 2 - Math.abs(y - column.centerY)) / .34));
          const gaps = column.gaps.reduce((visibility, gap) =>
            visibility * Math.max(0, Math.min(1, (Math.abs(y - gap.y) - gap.width / 2) / .16)), 1);
          const visible = edge * gaps;
          const chosen = fieldRandom() < column.density;
          const opacity = column.tier === 2 ? 1.15 + fieldRandom() * 1.6
            : column.tier === 1 ? .45 + fieldRandom() * .95 : .10 + fieldRandom() * .46;
          idleTargets[a + 3] = chosen ? opacity * visible : 0;
          resultTargets[a] = idleTargets[a] + column.shift;
          resultTargets[a + 1] = y;
          resultTargets[a + 2] = idleTargets[a + 2] + column.exitDepth;
          resultTargets[a + 3] = 0;
        }
      }
      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute('position', new THREE.BufferAttribute(position, 3));
      geometry.setAttribute('aData', new THREE.BufferAttribute(attrs, 4));
      geometry.setAttribute('aIdle', new THREE.BufferAttribute(idleTargets, 4));
      geometry.setAttribute('aResult', new THREE.BufferAttribute(resultTargets, 4));
      geometry.setAttribute('aStrand', new THREE.BufferAttribute(strandIds, 1));
      geometry.setAttribute('aFieldExitRate', new THREE.BufferAttribute(fieldExitRates, 1));
      // aData: shade, opacity, drift amplitude, phase. Motion is computed on the GPU.
      const material = new THREE.ShaderMaterial({
        transparent: true,
        depthTest: false,
        depthWrite: false,
        blending: THREE.NormalBlending,
        uniforms: {
          uTime: { value: 0 },
          uMotion: { value: reduced.matches ? 0 : 1 },
          uPointer: { value: new THREE.Vector2(100, 100) },
          uPointerStrength: { value: 0 },
          uPixelRatio: { value: renderer.getPixelRatio() },
          uEntrance: { value: entering && !reduced.matches ? 0 : 1 },
          uHomeToIdle: { value: 0 },
          uToResults: { value: 0 },
          uResultRawProgress: { value: 0 },
          uResultProjectionView: { value: resultProjectionView },
          uResultStartDepth: { value: resultFlowConfig.startDepth },
          uResultStartOffsetX: { value: resultFlowConfig.startOffsetX },
          uResultStartOpacity: { value: resultFlowConfig.startOpacity },
          uResultApproachPower: { value: resultFlowConfig.approachPower },
          uResultVerticalExtent: { value: 7 },
          uResultGuideScale: { value: 1 },
          uResultCameraDistance: { value: resultFlowConfig.cameraDistance },
          uResultStrandDelay: { value: new THREE.Vector4(...resultFlowConfig.strandDelay) },
          uResultStrandDepth: { value: new THREE.Vector4(...resultFlowConfig.strandStartDepth) },
          uFieldExitPower: { value: resultFlowConfig.fieldExitPower },
          uFieldFade: { value: new THREE.Vector2(...resultFlowConfig.fieldFade) }
        },
        vertexShader: `
          attribute vec4 aData;
          attribute vec4 aIdle, aResult;
          attribute float aStrand, aFieldExitRate;
          uniform float uTime, uMotion, uPointerStrength, uPixelRatio, uEntrance, uHomeToIdle, uToResults, uResultRawProgress;
          uniform float uResultStartDepth, uResultStartOffsetX, uResultStartOpacity, uResultApproachPower, uFieldExitPower;
          uniform float uResultVerticalExtent, uResultGuideScale, uResultCameraDistance;
          uniform vec4 uResultStrandDelay, uResultStrandDepth;
          uniform vec2 uFieldFade;
          uniform mat4 uResultProjectionView;
          uniform vec2 uPointer;
          varying float vShade, vOpacity;
          void main() {
            vec3 baseP = mix(position, aIdle.xyz, uHomeToIdle);
            float travel = aStrand < 0. ? min(1., pow(uToResults, uFieldExitPower) * aFieldExitRate) : uToResults;
            baseP = mix(baseP, aResult.xyz, travel);
            vec3 p = baseP;
            float phase = aData.w;
            float amp = aData.z * uMotion * mix(1.45, 1., uEntrance) * mix(1., .42, uHomeToIdle);
            // Independent, continuous 3D paths stay close to each particle's home.
            p.x += amp * (sin(uTime * .58 + phase + position.y * 1.9) + .42 * sin(uTime * .31 + position.z * 3.4 + phase * 2.2));
            p.y += amp * (cos(uTime * .48 + phase * 1.6 + position.x * 1.4) + .30 * sin(uTime * .26 + position.z * 2.3));
            p.z += amp * sin(uTime * .39 + phase * 2.1 + position.x * 2.1);
            float settling = (1. - uEntrance) * .055;
            p += settling * vec3(sin(phase * 3.1 + position.y), cos(phase * 2.7 + position.x), sin(phase * 2.3));
            vec2 delta = p.xy - uPointer;
            float influence = exp(-dot(delta, delta) * .42) * uPointerStrength * uMotion;
            p.xy += normalize(delta + vec2(.0001)) * influence * .055;
            vShade = aData.x;
            float shapeOpacity = mix(1., aIdle.w, uHomeToIdle);
            shapeOpacity = mix(shapeOpacity, aResult.w, uToResults);
            if (aStrand < 0. && uToResults > 0.)
              shapeOpacity = aIdle.w * (1. - smoothstep(uFieldFade.x, uFieldFade.y, uToResults));
            vec4 projected = projectionMatrix * modelViewMatrix * vec4(p, 1.);
            if (aStrand >= 0. && uResultRawProgress > 0.) {
              float delay = aStrand < .5 ? uResultStrandDelay.x
                : aStrand < 1.5 ? uResultStrandDelay.y
                : aStrand < 2.5 ? uResultStrandDelay.z : uResultStrandDelay.w;
              float depthOffset = aStrand < .5 ? uResultStrandDepth.x
                : aStrand < 1.5 ? uResultStrandDepth.y
                : aStrand < 2.5 ? uResultStrandDepth.z : uResultStrandDepth.w;
              float strandTime = clamp((uResultRawProgress - delay) / (1. - delay), 0., 1.);
              float approach = pow(smoothstep(0., 1., strandTime), uResultApproachPower);
              vec3 target = aResult.xyz + (p - baseP) + vec3(uResultStartOffsetX * (1. - approach),
                0., (uResultStartDepth + depthOffset) * (1. - approach));
              // Preserve the projected vertical coverage at every depth, including delayed branches.
              float finalDistance = uResultCameraDistance - uResultGuideScale * aResult.z;
              float currentDistance = uResultCameraDistance - uResultGuideScale * target.z;
              target.y = aResult.y * uResultVerticalExtent * currentDistance / finalDistance
                + (p.y - baseP.y);
              projected = uResultProjectionView * modelMatrix * vec4(target, 1.);
              shapeOpacity = aResult.w * mix(uResultStartOpacity, 1., smoothstep(0., .82, approach))
                * smoothstep(0., .09, uToResults);
            }
            vOpacity = aData.y * shapeOpacity * mix(.10, 1., uEntrance);
            gl_Position = projected;
            gl_PointSize = min(1.65, uPixelRatio * (0.72 + .54 * fract(phase * 17.1)));
          }
        `,
        fragmentShader: `
          varying float vShade, vOpacity;
          void main() {
            vec2 c = gl_PointCoord - .5;
            if (dot(c,c) > .24) discard;
            float edge = 1.0 - smoothstep(.06, .24, dot(c,c));
            gl_FragColor = vec4(vec3(vShade), vOpacity * edge);
          }
        `
      });
      const cloud = new THREE.Points(geometry, material);
      cloud.frustumCulled = false;
      guide.add(cloud);

      const pointerTarget = new THREE.Vector2(100, 100);
      const pointerNow = new THREE.Vector2(100, 100);
      let pointerStrength = 0;
      let strengthTarget = 0;
      let frame = 0;
      let last = 0;
      let elapsed = 0;
      let entrance = entering && !reduced.matches ? 0 : 1;
      let entryStartedAt = 0;
      let entryUiShown = false;
      let entryDone = !entering;
      let morph = null;
      let homeGuideX = .32;
      const easeMorph = t => t * t * (3 - 2 * t);
      function setView(view, duration = 1400, options = {}) {
        const targetIdle = view === 'home' ? 0 : 1;
        const targetResults = view === 'search-results' ? 1 : 0;
        const targetGuideX = view === 'home' ? homeGuideX : 0;
        if (reduced.matches || duration <= 0) {
          material.uniforms.uHomeToIdle.value = targetIdle;
          material.uniforms.uToResults.value = targetResults;
          material.uniforms.uResultRawProgress.value = targetResults;
          guide.position.x = targetGuideX;
          morph = null;
          options?.onProgress?.(1);
          renderer.render(scene, camera);
          return;
        }
        morph = {
          start: performance.now(), duration,
          fromIdle: material.uniforms.uHomeToIdle.value,
          fromResults: material.uniforms.uToResults.value,
          fromRawResults: material.uniforms.uResultRawProgress.value,
          fromGuideX: guide.position.x,
          targetIdle, targetResults, targetGuideX,
          particleEnd: options?.particleEnd ?? 1,
          onProgress: options?.onProgress
        };
        morph.onProgress?.(0);
        requestFrame();
      }

      function finishEntry() {
        if (entryDone) return;
        entryDone = true;
        entrance = 1;
        material.uniforms.uEntrance.value = 1;
        root.classList.add('entry-ui-visible');
        rail.inert = false;
        root.classList.remove('library-entry', 'entry-ready', 'entry-ui-visible');
      }

      function resize() {
        const w = visual.clientWidth, h = visual.clientHeight;
        if (!w || !h) return;
        renderer.setSize(w, h, false);
        const mobile = window.innerWidth <= 740;
        const worldHeight = mobile ? 9.6 : 9.35;
        const ratio = w / h;
        camera.top = worldHeight / 2;
        camera.bottom = -worldHeight / 2;
        camera.left = -worldHeight * ratio / 2;
        camera.right = worldHeight * ratio / 2;
        camera.updateProjectionMatrix();
        resultCamera.aspect = ratio;
        resultCamera.fov = 2 * Math.atan(worldHeight / (2 * resultFlowConfig.cameraDistance)) * 180 / Math.PI;
        resultCamera.updateProjectionMatrix();
        resultCamera.updateMatrixWorld();
        resultProjectionView.multiplyMatrices(resultCamera.projectionMatrix, resultCamera.matrixWorldInverse);
        const fit = Math.min(1, (worldHeight * ratio) / 10.3);
        guide.scale.setScalar(mobile ? Math.min(fit, .26) : fit * .92);
        const visualRect = visual.getBoundingClientRect();
        const railLeft = rail.getBoundingClientRect().left;
        const targetRight = window.innerWidth - railLeft;
        // Project the counter rim to the screen with the same outer margin as the rail.
        homeGuideX = mobile ? .05
          : (targetRight - visualRect.left - w / 2) * worldHeight / h - counterRadiusX * guide.scale.x;
        if (morph && morph.targetIdle === 0) morph.targetGuideX = homeGuideX;
        else if (!morph) guide.position.x = document.querySelector('.app').classList.contains('mode-search') ? 0 : homeGuideX;
        guide.position.y = document.querySelector('.app').classList.contains('mode-search') ? 0 : mobile ? -.50 : -.05;
        material.uniforms.uResultGuideScale.value = guide.scale.x;
        material.uniforms.uResultVerticalExtent.value = worldHeight / (2 * guide.scale.x) * resultFlowConfig.overscan;
        material.uniforms.uPixelRatio.value = renderer.getPixelRatio();
        renderer.render(scene, camera);
        window.dispatchEvent(new Event('library:result-resize'));
      }

      function projectResultNodes(anchors) {
        const w = visual.clientWidth, h = visual.clientHeight;
        guide.updateMatrixWorld(true);
        resultCamera.updateMatrixWorld(true);
        return anchors.map(({ strand, yFraction }) => {
          let nearest = null;
          let distance = Infinity;
          for (let step = 0; step <= 160; step++) {
            const t = step / 160;
            const point = flowCenter(t);
            point.x += branchOffset(strand, t);
            point.y *= material.uniforms.uResultVerticalExtent.value;
            point.applyMatrix4(guide.matrixWorld).project(resultCamera);
            const x = (point.x + 1) * w / 2;
            const y = (1 - point.y) * h / 2;
            const delta = Math.abs(y - yFraction * h);
            if (delta < distance) { nearest = { x, y }; distance = delta; }
          }
          return nearest;
        });
      }

      visual.addEventListener('pointermove', event => {
        const rect = visual.getBoundingClientRect();
        const nx = (event.clientX - rect.left) / rect.width;
        const ny = (event.clientY - rect.top) / rect.height;
        const v = new THREE.Vector3(nx * 2 - 1, 1 - ny * 2, 0).unproject(camera);
        pointerTarget.set((v.x - guide.position.x) / guide.scale.x, (v.y - guide.position.y) / guide.scale.y);
        strengthTarget = 1;
      }, { passive: true });
      visual.addEventListener('pointerleave', () => { strengthTarget = 0; }, { passive: true });
      reduced.addEventListener('change', () => {
        material.uniforms.uMotion.value = reduced.matches ? 0 : 1;
        if (reduced.matches) { finishEntry(); entrance = 1; material.uniforms.uEntrance.value = 1; renderer.render(scene, camera); }
        else if (!document.hidden) requestFrame();
      });
      const observer = new ResizeObserver(resize);
      observer.observe(visual);
      resize();
      if (entering) {
        entryStartedAt = performance.now();
        root.classList.add('entry-ready');
        if (reduced.matches) {
          renderer.render(scene, camera);
          finishEntry();
        }
      }

      function requestFrame() { if (!frame) frame = requestAnimationFrame(tick); }
      function tick(now) {
        frame = 0;
        if (document.hidden || reduced.matches) return;
        const delta = Math.min(.05, (now - (last || now)) / 1000);
        last = now;
        elapsed += delta;
        pointerNow.lerp(pointerTarget, .045);
        pointerStrength += (strengthTarget - pointerStrength) * .035;
        if (morph) {
          const t = Math.max(0, Math.min(1, (now - morph.start) / morph.duration));
          const eased = easeMorph(t);
          const resultTime = morph.targetResults > morph.fromResults
            ? Math.min(1, t / morph.particleEnd) : t;
          material.uniforms.uHomeToIdle.value = morph.fromIdle + (morph.targetIdle - morph.fromIdle) * eased;
          material.uniforms.uToResults.value = morph.fromResults
            + (morph.targetResults - morph.fromResults) * easeMorph(resultTime);
          material.uniforms.uResultRawProgress.value = morph.fromRawResults
            + (morph.targetResults - morph.fromRawResults) * resultTime;
          guide.position.x = morph.fromGuideX + (morph.targetGuideX - morph.fromGuideX) * eased;
          morph.onProgress?.(t);
          if (t >= 1) morph = null;
        }
        if (!entryDone) {
          const progress = Math.max(0, Math.min(1, (now - entryStartedAt) / libraryEntryTiming.particle));
          entrance = progress * progress * (3 - 2 * progress);
          if (!entryUiShown && now - entryStartedAt >= libraryEntryTiming.uiDelay) {
            entryUiShown = true;
            root.classList.add('entry-ui-visible');
          }
        }
        material.uniforms.uTime.value = elapsed;
        material.uniforms.uPointer.value.copy(pointerNow);
        material.uniforms.uPointerStrength.value = pointerStrength;
        material.uniforms.uEntrance.value = entrance;
        renderer.render(scene, camera);
        if (!entryDone && now - entryStartedAt >= libraryEntryTiming.particle) finishEntry();
        requestFrame();
      }
      document.addEventListener('visibilitychange', () => {
        if (!document.hidden) { last = 0; requestFrame(); }
      });
      if (!reduced.matches) requestFrame();

      // Shape targets can later be swapped without replacing the Points object.
      window.libraryParticleGuide = {
        particleCount: count,
        setView, projectResultNodes,
        morphTo(shapeName) { setView(shapeName === 'guide' ? 'home' : shapeName); },
        returnToGuide() { setView('home'); }
      };
      window.dispatchEvent(new Event('library:particles-ready'));
    }