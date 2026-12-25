/**
 * @file 中文下载页的渐进增强模块。只处理猫咪预览、安装说明和 Windows 架构选择。
 * 安装包始终由静态链接提供，设备信息只在当前页面使用。
 */
"use strict";

/** 让支持原生对话框的浏览器在当前页展示安装指引，保留普通链接的备用行为。 */
function enableGuide() {
  // 浏览器不支持对话框时直接打开中文 README。
  const guide = document.querySelector("#guide");
  if (typeof guide.showModal !== "function") return;
  document.querySelector("#instructions").addEventListener("click", event => {
    if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    guide.showModal();
  });

  // 点击外侧蒙层时关闭，正文和内边距仍可正常选取。
  guide.addEventListener("click", event => {
    if (event.target !== guide) return;
    const box = guide.getBoundingClientRect();
    if (event.clientX < box.left || event.clientX > box.right ||
        event.clientY < box.top || event.clientY > box.bottom) guide.close();
  });
}

/** 浏览器明确提供 Windows ARM64 信号时，将首选包与备用包互换。 */
async function chooseWindowsPackage() {
  // 移动设备、Mac 和不提供架构信息的浏览器均保留两个原始链接。
  const client = navigator.userAgentData;
  if (client?.platform !== "Windows" || !client.getHighEntropyValues) return;
  try {
    const info = await client.getHighEntropyValues(["architecture", "bitness"]);
    if (info.architecture !== "arm" || info.bitness !== "64") return;
  } catch {
    // 浏览器隐私策略拒绝读取时，仍可手动选择 ARM64。
    return;
  }

  // 同步修改链接、架构说明和备用入口，沿用工作流生成的相同版本路径。
  const primary = document.querySelector("#windows");
  const other = document.querySelector("#windows-other");
  [primary.href, other.href] = [other.href, primary.href];
  document.querySelector("#windows-note").textContent = "Windows 11 · ARM64";
  other.textContent = "Windows x64";
}

/** 使用本地原画切换毛色和叫声姿势，只有主动点击猫咪才会播放音效。 */
function enablePreview() {
  // 记录当前预览选择，退出页面时不写入用户设备。
  const cat = document.querySelector("#cat");
  const pose = document.querySelector("#pose");
  const voice = document.querySelector("#voice");
  const controls = document.querySelector(".coats");
  const status = document.querySelector("#sound-status");
  let coat = "black";
  let restoreTimer;

  /** 让图像和无障碍描述始终对应同一毛色与姿势。 */
  function showPose(calling) {
    // 仅改变本地原画路径，保持画布尺寸和页面布局稳定。
    const name = coat === "orange" ? "橘猫" : "黑猫";
    pose.src = `./Web/media/${coat}-${calling ? "meow" : "sit"}.png`;
    pose.alt = calling ? `正在叫的${name}` : `坐在黄色地垫上的${name}`;
    cat.setAttribute("aria-label", `听${name}叫一声`);
    cat.classList.toggle("calling", calling);
  }

  // 切换毛色不会触发音效，也不改变桌面程序的设置。
  const options = controls.querySelectorAll("[data-coat]");
  for (const option of options) {
    option.addEventListener("click", () => {
      coat = option.dataset.coat;
      for (const item of options) item.setAttribute("aria-pressed", String(item === option));
      showPose(cat.classList.contains("calling"));
    });
  }

  // 连点时重用同一音轨和定时器，避免叫声叠加或提前切回坐姿。
  cat.addEventListener("click", () => {
    clearTimeout(restoreTimer);
    showPose(true);
    restoreTimer = setTimeout(() => showPose(false), 1050);
    status.textContent = "";
    voice.currentTime = 0;
    voice.play().catch(error => {
      if (error.name !== "AbortError") status.textContent = "当前浏览器无法播放猫叫声。";
    });
  });
  controls.hidden = false;
  cat.disabled = false;
}

enableGuide();
chooseWindowsPackage();
enablePreview();
