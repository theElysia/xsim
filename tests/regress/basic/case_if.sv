module case_if_test (
    input  wire [1:0] sel,
    input  wire [7:0] a,
    input  wire [7:0] b,
    input  wire [7:0] c,
    input  wire [7:0] d,
    output reg  [7:0] y_case,
    output reg  [7:0] y_if
);
    // case 语句
    always_comb begin
        case (sel)
            2'b00: y_case = a;
            2'b01: y_case = b;
            2'b10: y_case = c;
            default: y_case = d;
        endcase
    end

    // if/else 语句
    always_comb begin
        if (sel == 2'b00)
            y_if = a;
        else if (sel == 2'b01)
            y_if = b;
        else if (sel == 2'b10)
            y_if = c;
        else
            y_if = d;
    end
endmodule
