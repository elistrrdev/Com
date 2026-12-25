use std::fs;
use std::io::{Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::sync::mpsc::Sender;
use std::thread;
use std::time::Duration;

use com_shared::paths;

use crate::config::ServerEntry;
use crate::AppEvent;

fn write_varint(out: &mut Vec<u8>, mut v: u32) {
    loop {
        let mut b = (v & 0x7f) as u8;
        v >>= 7;
        if v != 0 {
            b |= 0x80;
        }
        out.push(b);
        if v == 0 {
            break;
        }
    }
}

fn read_varint<R: Read>(r: &mut R) -> Option<u32> {
    let mut num = 0u32;
    let mut shift = 0u32;
    loop {
        let mut b = [0u8; 1];
        r.read_exact(&mut b).ok()?;
        num |= ((b[0] & 0x7f) as u32) << shift;
        if (b[0] & 0x80) == 0 {
            return Some(num);
        }
        shift += 7;
        if shift >= 35 {
            return None;
        }
    }
}

pub fn split_host_port(addr: &str) -> (String, u16) {
    let trimmed = addr.trim();
    if let Some(idx) = trimmed.rfind(':') {
        if let Ok(p) = trimmed[idx + 1..].parse::<u16>() {
            return (trimmed[..idx].to_string(), p);
        }
    }
    (trimmed.to_string(), 25565)
}

pub fn ping_server(addr: &str, version_str: &str) -> Option<(u32, u32)> {
    let (host, port) = split_host_port(addr);
    let sock = format!("{}:{}", host, port).to_socket_addrs().ok()?.next()?;
    let mut stream = TcpStream::connect_timeout(&sock, Duration::from_secs(3)).ok()?;
    let _ = stream.set_read_timeout(Some(Duration::from_secs(3)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(3)));

    let proto = if version_str == "1.7.10" { 5u32 } else { 47u32 };
    let mut hs = Vec::new();
    write_varint(&mut hs, 0);
    write_varint(&mut hs, proto);
    write_varint(&mut hs, host.len() as u32);
    hs.extend_from_slice(host.as_bytes());
    hs.extend_from_slice(&port.to_be_bytes());
    write_varint(&mut hs, 1);

    let mut pkt = Vec::new();
    write_varint(&mut pkt, hs.len() as u32);
    pkt.extend_from_slice(&hs);
    pkt.extend_from_slice(&[1, 0]);
    stream.write_all(&pkt).ok()?;
    stream.flush().ok()?;

    let _len = read_varint(&mut stream)?;
    let id = read_varint(&mut stream)?;
    if id != 0 {
        return None;
    }
    let json_len = read_varint(&mut stream)? as usize;
    if json_len == 0 || json_len > 2 * 1024 * 1024 {
        return None;
    }
    let mut buf = vec![0u8; json_len];
    stream.read_exact(&mut buf).ok()?;
    let val: serde_json::Value = serde_json::from_slice(&buf).ok()?;
    let online = val.get("players")?.get("online")?.as_u64()? as u32;
    let max = val.get("players")?.get("max")?.as_u64().unwrap_or(0) as u32;
    Some((online, max))
}

pub fn spawn_ping_all(servers: Vec<ServerEntry>, version_str: String, tx: Sender<AppEvent>) {
    for (idx, srv) in servers.into_iter().enumerate() {
        let ver = version_str.clone();
        let t = tx.clone();
        thread::spawn(move || {
            let res = ping_server(&srv.address, &ver);
            let _ = t.send(AppEvent::ServerPing {
                index: idx,
                online: res.map(|x| x.0),
            });
        });
    }
}

fn nbt_write_str(out: &mut Vec<u8>, s: &str) {
    let b = s.as_bytes();
    out.extend_from_slice(&(b.len() as u16).to_be_bytes());
    out.extend_from_slice(b);
}

fn nbt_write_tag_str(out: &mut Vec<u8>, name: &str, val: &str) {
    out.push(8);
    nbt_write_str(out, name);
    nbt_write_str(out, val);
}

pub fn write_servers_dat(servers: &[ServerEntry]) -> std::io::Result<()> {
    let mut out = Vec::new();
    out.push(10);
    nbt_write_str(&mut out, "");
    out.push(9);
    nbt_write_str(&mut out, "servers");
    out.push(10);
    out.extend_from_slice(&(servers.len() as u32).to_be_bytes());
    for s in servers {
        nbt_write_tag_str(&mut out, "ip", &s.address);
        nbt_write_tag_str(&mut out, "name", &s.name);
        out.push(0);
    }
    out.push(0);
    let dir = paths::game_dir();
    fs::create_dir_all(&dir)?;
    fs::write(dir.join("servers.dat"), out)
}