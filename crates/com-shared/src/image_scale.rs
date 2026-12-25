use std::io::Cursor;

pub struct RgbaImage {
    pub width: u32,
    pub height: u32,
    pub rgba: Vec<u8>,
}

pub fn decode_png(bytes: &[u8]) -> Option<RgbaImage> {
    let decoder = png::Decoder::new(Cursor::new(bytes));
    let mut reader = decoder.read_info().ok()?;
    let buf_size = reader.output_buffer_size()?;
    let mut buf = vec![0u8; buf_size];
    let info = reader.next_frame(&mut buf).ok()?;
    let src = &buf[..info.buffer_size()];
    let w = info.width;
    let h = info.height;
    let pixels = (w as usize) * (h as usize);
    let mut rgba = vec![0u8; pixels * 4];
    match info.color_type {
        png::ColorType::Rgba => {
            rgba.copy_from_slice(&src[..pixels * 4]);
        }
        png::ColorType::Rgb => {
            for i in 0..pixels {
                rgba[i * 4] = src[i * 3];
                rgba[i * 4 + 1] = src[i * 3 + 1];
                rgba[i * 4 + 2] = src[i * 3 + 2];
                rgba[i * 4 + 3] = 255;
            }
        }
        png::ColorType::GrayscaleAlpha => {
            for i in 0..pixels {
                let g = src[i * 2];
                rgba[i * 4] = g;
                rgba[i * 4 + 1] = g;
                rgba[i * 4 + 2] = g;
                rgba[i * 4 + 3] = src[i * 2 + 1];
            }
        }
        png::ColorType::Grayscale => {
            for i in 0..pixels {
                let g = src[i];
                rgba[i * 4] = g;
                rgba[i * 4 + 1] = g;
                rgba[i * 4 + 2] = g;
                rgba[i * 4 + 3] = 255;
            }
        }
        _ => return None,
    }
    Some(RgbaImage { width: w, height: h, rgba })
}

pub fn downsample_to_bgra_premul(src: &RgbaImage, dst_w: u32, dst_h: u32) -> Vec<u8> {
    let dw = dst_w.max(1) as usize;
    let dh = dst_h.max(1) as usize;
    let sw = src.width as usize;
    let sh = src.height as usize;
    let scale_x = sw as f64 / dw as f64;
    let scale_y = sh as f64 / dh as f64;
    let mut out = vec![0u8; dw * dh * 4];

    for dy in 0..dh {
        let sy0 = dy as f64 * scale_y;
        let sy1 = (dy + 1) as f64 * scale_y;
        let iy0 = sy0.floor() as usize;
        let iy1 = (sy1.ceil() as usize).min(sh);

        for dx in 0..dw {
            let sx0 = dx as f64 * scale_x;
            let sx1 = (dx + 1) as f64 * scale_x;
            let ix0 = sx0.floor() as usize;
            let ix1 = (sx1.ceil() as usize).min(sw);

            let mut acc_r = 0.0f64;
            let mut acc_g = 0.0f64;
            let mut acc_b = 0.0f64;
            let mut acc_a = 0.0f64;
            let mut weight_sum = 0.0f64;

            for sy in iy0..iy1 {
                let y_top = sy as f64;
                let y_bot = (sy + 1) as f64;
                let wy = (sy1.min(y_bot) - sy0.max(y_top)).max(0.0);
                if wy <= 0.0 {
                    continue;
                }
                let row = sy * sw * 4;
                for sx in ix0..ix1 {
                    let x_left = sx as f64;
                    let x_right = (sx + 1) as f64;
                    let wx = (sx1.min(x_right) - sx0.max(x_left)).max(0.0);
                    let w = wx * wy;
                    if w <= 0.0 {
                        continue;
                    }
                    let idx = row + sx * 4;
                    let a = src.rgba[idx + 3] as f64 / 255.0;
                    acc_r += (src.rgba[idx] as f64 / 255.0) * a * w;
                    acc_g += (src.rgba[idx + 1] as f64 / 255.0) * a * w;
                    acc_b += (src.rgba[idx + 2] as f64 / 255.0) * a * w;
                    acc_a += a * w;
                    weight_sum += w;
                }
            }

            let out_idx = (dy * dw + dx) * 4;
            if weight_sum > 0.0 {
                let inv = 255.0 / weight_sum;
                let pr = (acc_r * inv).round().clamp(0.0, 255.0) as u8;
                let pg = (acc_g * inv).round().clamp(0.0, 255.0) as u8;
                let pb = (acc_b * inv).round().clamp(0.0, 255.0) as u8;
                let pa = (acc_a * inv).round().clamp(0.0, 255.0) as u8;
                out[out_idx] = pb.min(pa);
                out[out_idx + 1] = pg.min(pa);
                out[out_idx + 2] = pr.min(pa);
                out[out_idx + 3] = pa;
            }
        }
    }
    out
}

pub fn decode_png_bgra_sized(bytes: &[u8], dst_w: u32, dst_h: u32) -> Option<Vec<u8>> {
    let img = decode_png(bytes)?;
    Some(downsample_to_bgra_premul(&img, dst_w, dst_h))
}