fn main() {
    println!("cargo:rerun-if-changed=com.rc");
    println!("cargo:rerun-if-changed=com.manifest");
    println!("cargo:rerun-if-changed=../../assets/logo.ico");
    println!("cargo:rerun-if-changed=../../assets/logo-bg.ico");
    println!("cargo:rerun-if-changed=../../assets/logo-grey.ico");
    let _ = embed_resource::compile("com.rc", embed_resource::NONE);
}